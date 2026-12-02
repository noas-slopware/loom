// Settings > Audio's device list (settings_audio.broo:852-1046): one group per RAAT server ("This PC", "Connected to
// Roon Server", or the machine) with "Scan for devices", the uncommon devices behind "Show all", then Roon Ready, Roon
// Tested, Other network devices, Squeezebox and HQPlayer. Each device: its name, IP, HDMI badge, output, connection
// and status lines, "Uncertified", Enable (with Roon's product picker, AirPlay code or password) and the settings menu
// (Device setup, Retry, Remove, Force Exit, Device info, Disable).
#include "pages.h"
#include "settings.h"

#include "../zones.h"

#include <adwaita.h>

#include <algorithm>
#include <map>
#include <memory>
#include <set>

namespace loom::gtk {

namespace {

Store &S() { return app().store; }

// The open page's rebuild (the Show all toggles redraw without a prop change).
std::function<void()> g_rebuild;
void rebuildLater()
{
    g_idle_add_once(+[](gpointer) {
        if (g_rebuild)
            g_rebuild();
    }, nullptr);
}

std::set<std::string> &expandedServers()
{
    static std::set<std::string> s;
    return s;
}

void askText(const std::string &heading, const std::string &body, const std::string &placeholder, const std::string &ok, bool secret,
             std::function<void(const std::string &)> done)
{
    AdwDialog *d = adw_alert_dialog_new(heading.c_str(), body.empty() ? nullptr : body.c_str());
    GtkWidget *e = secret ? gtk_password_entry_new() : gtk_entry_new();
    if (secret)
        gtk_password_entry_set_show_peek_icon(GTK_PASSWORD_ENTRY(e), TRUE);
    else
        gtk_entry_set_placeholder_text(GTK_ENTRY(e), placeholder.c_str());
    gtk_widget_set_name(e, "audio-ask-entry");
    adw_alert_dialog_set_extra_child(ADW_ALERT_DIALOG(d), e);
    adw_alert_dialog_add_response(ADW_ALERT_DIALOG(d), "cancel", "Cancel");
    adw_alert_dialog_add_response(ADW_ALERT_DIALOG(d), "ok", ok.c_str());
    adw_alert_dialog_set_response_appearance(ADW_ALERT_DIALOG(d), "ok", ADW_RESPONSE_SUGGESTED);
    adw_alert_dialog_set_response_enabled(ADW_ALERT_DIALOG(d), "ok", FALSE);
    adw_alert_dialog_set_default_response(ADW_ALERT_DIALOG(d), "ok");
    on(e, "changed", [d, e] { adw_alert_dialog_set_response_enabled(ADW_ALERT_DIALOG(d), "ok", gtk_editable_get_text(GTK_EDITABLE(e))[0] != 0); });
    auto *fn = new std::function<void(const std::string &)>(std::move(done));
    g_object_set_data_full(G_OBJECT(d), "fn", fn, +[](gpointer p) { delete static_cast<std::function<void(const std::string &)> *>(p); });
    g_object_set_data(G_OBJECT(d), "entry", e);
    g_signal_connect(d, "response", cb(+[](AdwAlertDialog *d, const char *r, gpointer p) {
        if (g_strcmp0(r, "ok") == 0) {
            auto *e = static_cast<GtkWidget *>(g_object_get_data(G_OBJECT(d), "entry"));
            (*static_cast<std::function<void(const std::string &)> *>(p))(gtk_editable_get_text(GTK_EDITABLE(e)));
        }
    }), fn);
    sui::presentOver(d);
}

// dialog_airplay_password: a password at once, else the code the device shows after start_pin.
void enableAirPlay(JsonObject *d)
{
    const std::string oid = jstr(d, "oid"), name = jstr(d, "name");
    if (jbool(d, "requiresPassword")) {
        askText("Please enter your AirPlay device's password", "", "", "Ok", true,
                [oid](const std::string &pw) { S().call("enableAudioDevice", J{{"oid", oid}, {"password", pw}}); });
        return;
    }
    S().call("airplayStartPin", J{{"oid", oid}});
    askText("Enter the code shown on " + name, "", "Code", "Ok", false,
            [oid](const std::string &code) { S().call("enableAudioDevice", J{{"oid", oid}, {"password", code}}); });
}

// dialog_uncertified_roonready
void uncertifiedDialog(JsonObject *d, std::function<void()> enable)
{
    AdwDialog *dlg = adw_alert_dialog_new("There's a problem with this device.", nullptr);
    GtkWidget *box = vbox(8);
    gtk_box_append(GTK_BOX(box), label(jstr(d, "name") + (jstr(d, "ip").empty() ? "" : " (" + jstr(d, "ip") + ")"), {"heading"}, 0.5f));
    for (const char *t : {"Unfortunately, the manufacturer has not yet completed certification for this device.",
                          "Contact your device's manufacturer to find out when they expect this device to be certified for use with Roon."}) {
        GtkWidget *l = label(t, {}, 0.5f);
        gtk_label_set_wrap(GTK_LABEL(l), TRUE);
        gtk_label_set_justify(GTK_LABEL(l), GTK_JUSTIFY_CENTER);
        gtk_box_append(GTK_BOX(box), l);
    }
    gtk_box_append(GTK_BOX(box), linkLabel("<a href=\"http://go.roonlabs.com/Roon/uncertifiedroonreadylearnmore\">Learn more about Roon Ready certification</a>", {}, 0.5f));
    adw_alert_dialog_set_extra_child(ADW_ALERT_DIALOG(dlg), box);
    adw_alert_dialog_add_response(ADW_ALERT_DIALOG(dlg), "cancel", "Cancel");
    adw_alert_dialog_add_response(ADW_ALERT_DIALOG(dlg), "enable", "Enable");
    auto *fn = new std::function<void()>(std::move(enable));
    g_object_set_data_full(G_OBJECT(dlg), "fn", fn, +[](gpointer p) { delete static_cast<std::function<void()> *>(p); });
    g_signal_connect(dlg, "response", cb(+[](AdwAlertDialog *, const char *r, gpointer p) {
        if (g_strcmp0(r, "enable") == 0)
            (*static_cast<std::function<void()> *>(p))();
    }), fn);
    sui::presentOver(dlg);
}

void enableDevice(JsonObject *d)
{
    const std::string oid = jstr(d, "oid"), type = jstr(d, "deviceType"), name = jstr(d, "name");
    if (jstr(d, "productState") == "candidate_match") {   // ZN-98: pick the product, then enable
        openDevicePicker(false, oid, name);
        return;
    }
    if (type.find("AirPlay") != std::string::npos && (jbool(d, "requiresPassword") || jbool(d, "requiresVerification"))) {
        enableAirPlay(d);
        return;
    }
    S().call("enableAudioDevice", J{{"oid", oid}, {"deviceType", type}});
}

// dialog_add_hqplayer, then dialog_added_hqplayer once the device shows up
void addHqPlayer()
{
    AdwDialog *d = adw_alert_dialog_new("Add HQPlayer output", nullptr);
    GtkWidget *box = vbox(8);
    GtkWidget *t = linkLabel("Type the IP address of the device running HQPlayer below. If HQPlayer is running on the same device as your Roon Server, just leave "
                             "\"localhost\". <a href=\"http://go.roonlabs.com/Roon/kbhqplayer\">Knowledge Base</a>");
    gtk_label_set_wrap(GTK_LABEL(t), TRUE);
    gtk_box_append(GTK_BOX(box), t);
    GtkWidget *e = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(e), "Enter a network address");
    gtk_editable_set_text(GTK_EDITABLE(e), "localhost");
    gtk_widget_set_name(e, "hqplayer-host");
    gtk_box_append(GTK_BOX(box), label("Host name or IP address", {"caption-heading"}));
    gtk_box_append(GTK_BOX(box), e);
    gtk_box_append(GTK_BOX(box), label("Requires HQPlayer Desktop 4.16.2+ or HQPlayer Embedded 4.29.3+", {"dim-label", "caption"}));
    GtkWidget *err = label("Enter a network address", {"error", "caption"});
    gtk_widget_set_visible(err, FALSE);
    gtk_box_append(GTK_BOX(box), err);
    adw_alert_dialog_set_extra_child(ADW_ALERT_DIALOG(d), box);
    adw_alert_dialog_add_response(ADW_ALERT_DIALOG(d), "cancel", "Cancel");
    adw_alert_dialog_add_response(ADW_ALERT_DIALOG(d), "add", "Add");
    adw_alert_dialog_set_response_appearance(ADW_ALERT_DIALOG(d), "add", ADW_RESPONSE_SUGGESTED);
    on(e, "changed", [d, e, err] {
        const bool empty = gtk_editable_get_text(GTK_EDITABLE(e))[0] == 0;
        adw_alert_dialog_set_response_enabled(ADW_ALERT_DIALOG(d), "add", !empty);
        gtk_widget_set_visible(err, empty);
    });
    g_object_set_data(G_OBJECT(d), "entry", e);
    g_signal_connect(d, "response", cb(+[](AdwAlertDialog *d, const char *r, gpointer) {
        if (g_strcmp0(r, "add") != 0)
            return;
        auto *e = static_cast<GtkWidget *>(g_object_get_data(G_OBJECT(d), "entry"));
        // remember which HQPlayer devices exist, so the new one can be named in "HQPlayer added!"
        auto *known = new std::set<std::string>;
        JsonArray *hosts = S().propArr("audioDevices");
        for (guint h = 0; h < jlen(hosts); ++h)
            for (guint i = 0; i < jlen(jarr(jat(hosts, h), "devices")); ++i)
                if (jstr(jat(jarr(jat(hosts, h), "devices"), i), "listSection") == "hqplayer")
                    known->insert(jstr(jat(jarr(jat(hosts, h), "devices"), i), "oid"));
        S().call("coreAddHqPlayer", J{{"host", std::string(gtk_editable_get_text(GTK_EDITABLE(e)))}});
        GtkWidget *owner = sui::parentWidget();
        S().watch(owner, "audioDevices", [known] {
            if (known->count("done"))
                return;
            JsonArray *hosts = S().propArr("audioDevices");
            for (guint h = 0; h < jlen(hosts); ++h)
                for (guint i = 0; i < jlen(jarr(jat(hosts, h), "devices")); ++i) {
                    JsonObject *dv = jat(jarr(jat(hosts, h), "devices"), i);
                    if (jstr(dv, "listSection") != "hqplayer" || known->count(jstr(dv, "oid")))
                        continue;
                    known->insert("done");
                    AdwDialog *ok = adw_alert_dialog_new("HQPlayer added!", nullptr);
                    GtkWidget *b = vbox(8);
                    gtk_box_append(GTK_BOX(b), label(jstr(dv, "name"), {"heading"}, 0.5f));
                    GtkWidget *l = label("To configure your HQPlayer zone, visit Audio Settings.", {}, 0.5f);
                    gtk_label_set_wrap(GTK_LABEL(l), TRUE);
                    gtk_box_append(GTK_BOX(b), l);
                    adw_alert_dialog_set_extra_child(ADW_ALERT_DIALOG(ok), b);
                    adw_alert_dialog_add_response(ADW_ALERT_DIALOG(ok), "ok", "Ok");
                    sui::presentOver(ok);
                    return;
                }
        }, false);
    }), nullptr);
    sui::presentOver(d);
}

GtkWidget *deviceMenu(JsonObject *d)
{
    GtkWidget *mb = gtk_menu_button_new();
    gtk_menu_button_set_icon_name(GTK_MENU_BUTTON(mb), "emblem-system-symbolic");
    addClasses(mb, {"flat", "circular"});
    gtk_widget_set_valign(mb, GTK_ALIGN_CENTER);
    gtk_widget_set_tooltip_text(mb, "Settings");
    const std::string oid = jstr(d, "oid");
    gtk_widget_set_name(mb, ("audio-device-menu-" + oid).c_str());
    GtkWidget *pop = gtk_popover_new();
    GtkWidget *box = vbox(2);
    setMargins(box, 4);
    auto item = [&](const char *text, const char *name, std::function<void()> fn) {
        GtkWidget *b = gtk_button_new_with_label(text);
        addClasses(b, {"flat"});
        gtk_widget_set_name(b, (std::string(name) + "-" + oid).c_str());
        gtk_label_set_xalign(GTK_LABEL(gtk_button_get_child(GTK_BUTTON(b))), 0.0f);
        onClick(b, [pop, fn] {
            gtk_popover_popdown(GTK_POPOVER(pop));
            fn();
        });
        gtk_box_append(GTK_BOX(box), b);
    };
    const std::string ep = jstr(d, "endpointOid"), type = jstr(d, "deviceType");
    if (jbool(d, "supportsDeviceSetup"))
        item("Device setup", "audio-menu-setup", [oid, ep] { openDeviceSetupForDevice(oid, ep); });
    if (jbool(d, "canRetry"))
        item("Retry", "audio-menu-retry", [oid] { S().call("retryAudioDevice", J{{"oid", oid}}); });
    if (jbool(d, "canRemove"))
        item("Remove", "audio-menu-remove", [oid] { S().call("removeAudioDevice", J{{"oid", oid}}); });
    if (jbool(d, "supportsForceExit"))
        item("Force Exit", "audio-menu-forceexit", [oid] { S().call("forceExitAudioDevice", J{{"oid", oid}}); });
    if (jbool(d, "hasDeviceInfo")) {
        J held(d);
        item("Device info", "audio-menu-info", [held] { openDeviceInfo(held.obj()); });
    }
    item("Disable", "audio-menu-disable", [oid, type] { S().call("disableAudioDevice", J{{"oid", oid}, {"deviceType", type}}); });
    gtk_popover_set_child(GTK_POPOVER(pop), box);
    gtk_menu_button_set_popover(GTK_MENU_BUTTON(mb), pop);
    return mb;
}

GtkWidget *deviceRow(JsonObject *d)
{
    const std::string oid = jstr(d, "oid"), zoneId = jstr(d, "zoneId"), zoneOid = jstr(d, "zoneOid");
    const bool enabled = jbool(d, "enabled"), hasZone = jbool(d, "hasZone");
    const std::string zone = jstr(d, "zoneName"), dev = jstr(d, "name");
    GtkWidget *row = adw_action_row_new();
    adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), TRUE);
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), esc(enabled && !zone.empty() ? zone : dev).c_str());
    gtk_widget_set_name(row, ("audio-device-" + oid).c_str());
    std::vector<std::string> lines;
    if (enabled && !zone.empty() && zone != dev)
        lines.push_back(esc(dev));
    if (!jstr(d, "ip").empty())
        lines.push_back(esc(jstr(d, "ip")));
    if (jbool(d, "isHdmiPort"))
        lines.push_back(std::string(jbool(d, "sinkConnected") ? "✓ " : "− ") + esc(jstr(d, "hdmiText").empty() ? (jbool(d, "sinkConnected") ? "Display connected" : "No display connected") : jstr(d, "hdmiText")));
    if (!jstr(d, "outputName").empty())
        lines.push_back(esc(jstr(d, "outputName")));
    if (!jstr(d, "outputText").empty())
        lines.push_back(esc(jstr(d, "outputText")));
    if (!jstr(d, "connectionText").empty())
        lines.push_back(esc(jstr(d, "connectionText")));
    const std::string status = jstr(d, "statusText").empty() ? (enabled ? "Enabled" : "Disabled") : jstr(d, "statusText");
    lines.push_back(jbool(d, "statusFailed") ? "<span foreground=\"#e01b24\">" + esc(status) + "</span>" : esc(status));
    std::string sub;
    for (const auto &l : lines)
        sub += (sub.empty() ? "" : "\n") + l;
    adw_action_row_set_subtitle(ADW_ACTION_ROW(row), sub.c_str());
    adw_action_row_set_subtitle_lines(ADW_ACTION_ROW(row), 0);
    adw_action_row_add_prefix(ADW_ACTION_ROW(row), cover(jstr(d, "lineArt"), 40, CoverShape::Square, "audio-speakers-symbolic"));
    if (jbool(d, "notCertified")) {
        GtkWidget *mb = gtk_menu_button_new();
        gtk_menu_button_set_label(GTK_MENU_BUTTON(mb), "Uncertified");
        addClasses(mb, {"flat", "error"});
        gtk_widget_set_valign(mb, GTK_ALIGN_CENTER);
        gtk_widget_set_name(mb, ("audio-uncertified-" + oid).c_str());
        GtkWidget *pop = gtk_popover_new();
        GtkWidget *t = label("This device has not been certified by Roon Labs and may not function properly.");
        gtk_label_set_wrap(GTK_LABEL(t), TRUE);
        gtk_label_set_max_width_chars(GTK_LABEL(t), 32);
        setMargins(t, 8);
        gtk_popover_set_child(GTK_POPOVER(pop), t);
        gtk_menu_button_set_popover(GTK_MENU_BUTTON(mb), pop);
        adw_action_row_add_suffix(ADW_ACTION_ROW(row), mb);
    }
    if (hasZone && !zoneId.empty() && zoneId != S().propStr("currentZoneId"))
        adw_action_row_add_suffix(ADW_ACTION_ROW(row), sui::rowButton("Use Zone", [zoneId] { S().setProp("currentZoneId", Jv(zoneId)); }, {"flat"}));
    if (hasZone && !zoneOid.empty()) {
        GtkWidget *rn = iconButton("document-edit-symbolic", "Rename zone", {"flat", "circular"});
        gtk_widget_set_valign(rn, GTK_ALIGN_CENTER);
        onClick(rn, [zoneOid, zone, dev] {
            sui::PromptOptions o;
            o.heading = "Rename zone";
            o.initial = zone.empty() ? dev : zone;
            o.onConfirm = [zoneOid](const std::string &n) { S().call("renameAudioZone", J{{"zoneOid", zoneOid}, {"name", n}}); };
            sui::prompt(o);
        });
        adw_action_row_add_suffix(ADW_ACTION_ROW(row), rn);
    }
    if (enabled)
        adw_action_row_add_suffix(ADW_ACTION_ROW(row), deviceMenu(d));
    else {
        J held(d);
        GtkWidget *en = sui::rowButton(jstr(d, "status") == "Enabling" ? "Enabling..." : "Enable", [held] {
            JsonObject *dv = held.obj();
            if (jbool(dv, "notCertified"))
                uncertifiedDialog(dv, [held] { enableDevice(held.obj()); });
            else
                enableDevice(dv);
        });
        gtk_widget_set_name(en, ("audio-enable-" + oid).c_str());
        adw_action_row_add_suffix(ADW_ACTION_ROW(row), en);
        if (jbool(d, "canRetry"))
            adw_action_row_add_suffix(ADW_ACTION_ROW(row), sui::rowButton("Retry", [oid] { S().call("retryAudioDevice", J{{"oid", oid}}); }, {"flat"}));
    }
    return row;
}

// The header of a RAAT server group: "This PC", "Connected to Roon Server" or the machine; "Scan for devices".
GtkWidget *serverGroup(JsonObject *h)
{
    GtkWidget *g = adw_preferences_group_new();
    const bool here = jbool(h, "isThisMachine"), core = jbool(h, "isCore");
    const std::string title = here ? (windowCollapsed() ? "This Phone" : "This PC") : core ? "Connected to Roon Server" : jstr(h, "host");
    adw_preferences_group_set_title(ADW_PREFERENCES_GROUP(g), esc(title).c_str());
    std::string desc = core ? "These devices are connected to your Roon Server directly." : jstr(h, "ip");
    if (!core && !jstr(h, "version").empty())
        desc += (desc.empty() ? "" : " · ") + std::string("RAAT ") + jstr(h, "version");
    if (jbool(h, "softwareOlder"))
        desc += std::string(desc.empty() ? "" : "\n") + std::string("Warning: The software running on this ") + (windowCollapsed() ? "Phone" : "PC") + " is older than the software managing your Audio devices.";
    if (!desc.empty())
        adw_preferences_group_set_description(ADW_PREFERENCES_GROUP(g), esc(desc).c_str());
    const std::string server = jstr(h, "oid");
    if (!server.empty()) {
        GtkWidget *scan = gtk_button_new();
        GtkWidget *c = adw_button_content_new();
        const bool busy = jbool(h, "refreshing");
        adw_button_content_set_icon_name(ADW_BUTTON_CONTENT(c), "view-refresh-symbolic");
        adw_button_content_set_label(ADW_BUTTON_CONTENT(c), busy ? "Refreshing..." : "Scan for devices");
        gtk_button_set_child(GTK_BUTTON(scan), c);
        addClasses(scan, {"flat"});
        gtk_widget_set_sensitive(scan, !busy);
        gtk_widget_set_name(scan, ("audio-scan-" + server).c_str());
        onClick(scan, [server] { S().call("audioDeviceRefresh", J{{"server", server}}); });
        adw_preferences_group_set_header_suffix(ADW_PREFERENCES_GROUP(g), scan);
    }
    // the common devices; the rest behind "Show all" / "Show <n> more" / "Hide <n>" (Roon's split; here: enabled or the
    // system output are common unless loomd sends Roon's own `shown` flag (is_shown_device), which then decides)
    JsonArray *devs = jarr(h, "devices");
    std::vector<JsonObject *> shown, hidden;
    for (guint i = 0; i < jlen(devs); ++i) {
        JsonObject *d = jat(devs, i);
        const bool common = jhas(d, "shown") ? jbool(d, "shown") : (jbool(d, "enabled") || jbool(d, "isSystemOutput") || jbool(d, "statusFailed"));
        (common ? shown : hidden).push_back(d);
    }
    const bool open = expandedServers().count(server) > 0;
    for (JsonObject *d : shown)
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), deviceRow(d));
    if (shown.empty() && !hidden.empty() && !open) {
        GtkWidget *row = adw_action_row_new();
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), "No commonly used devices found. Click to see all available Audio devices.");
        adw_action_row_set_title_lines(ADW_ACTION_ROW(row), 0);
        gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), TRUE);
        on(row, "activated", [server] {
            expandedServers().insert(server);
            rebuildLater();
        });
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), row);
    }
    if (open)
        for (JsonObject *d : hidden)
            adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), deviceRow(d));
    if (!hidden.empty()) {
        GtkWidget *more = gtk_button_new_with_label(open ? ("Hide " + std::to_string(hidden.size())).c_str() : shown.empty() ? "Show all" : ("Show " + std::to_string(hidden.size()) + " more").c_str());
        addClasses(more, {"flat"});
        gtk_widget_set_halign(more, GTK_ALIGN_START);
        gtk_widget_set_name(more, ("audio-showall-" + server).c_str());
        onClick(more, [server, open] {
            if (open)
                expandedServers().erase(server);
            else
                expandedServers().insert(server);
            rebuildLater();
        });
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), more);
    }
    return g;
}

} // namespace

void buildAudioDevicesPage(GtkWidget *page)
{
    auto *groups = new std::vector<GtkWidget *>;
    g_object_set_data_full(G_OBJECT(page), "audio-groups", groups, +[](gpointer d) { delete static_cast<std::vector<GtkWidget *> *>(d); });
    auto rebuild = [page, groups] {
        sui::keepScroll(page, [&] {
            for (GtkWidget *g : *groups)
                adw_preferences_page_remove(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(g));
            groups->clear();
            auto add = [&](GtkWidget *g) {
                adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(g));
                groups->push_back(g);
            };
            JsonArray *hosts = S().propArr("audioDevices");
            if (!jlen(hosts)) {
                GtkWidget *g = adw_preferences_group_new();
                adw_preferences_group_set_title(ADW_PREFERENCES_GROUP(g), "Audio outputs");
                adw_preferences_group_set_description(ADW_PREFERENCES_GROUP(g), S().propStr("internalLink") == "connected" ? "No audio devices reported by Roon Core."
                                                                                                                      : "Audio devices appear once Loom is connected to your Roon Core.");
                add(g);
                return;
            }
            // RAAT servers: this machine first, then the Core's, then the others
            std::vector<JsonObject *> servers, others;
            for (guint i = 0; i < jlen(hosts); ++i)
                (jhas(jat(hosts, i), "machineId") ? servers : others).push_back(jat(hosts, i));
            std::stable_sort(servers.begin(), servers.end(), [](JsonObject *a, JsonObject *b) {
                auto rank = [](JsonObject *h) { return jbool(h, "isThisMachine") ? 0 : jbool(h, "isCore") ? 1 : 2; };
                return rank(a) < rank(b);
            });
            for (JsonObject *h : servers)
                add(serverGroup(h));
            // the networked devices by Roon's sections
            static const struct {
                const char *key, *title;
            } kSections[] = {{"roonReady", "Roon Ready"}, {"roonTested", "Roon Tested"}, {"other", "Other network devices"}, {"squeezebox", "Squeezebox"}, {"hqplayer", "HQPlayer"}};
            std::map<std::string, std::vector<JsonObject *>> bySection;
            for (JsonObject *h : others)
                for (guint i = 0; i < jlen(jarr(h, "devices")); ++i) {
                    JsonObject *d = jat(jarr(h, "devices"), i);
                    std::string sec = jstr(d, "listSection");
                    if (sec.empty() || sec == "raatServer")
                        sec = "other";
                    bySection[sec].push_back(d);
                }
            JsonObject *setup = jobj(S().propObj("serverSettings"), "setup");
            for (const auto &sec : kSections) {
                const std::string key = sec.key;
                const auto &list = bySection[key];
                const bool squeeze = key == "squeezebox", hq = key == "hqplayer";
                JsonObject *sb = jobj(setup, "squeezebox");
                const bool hqSupported = jbool(jobj(setup, "hqplayer"), "supported");
                if (list.empty() && !(squeeze && jbool(sb, "supported")) && !(hq && hqSupported))
                    continue;
                GtkWidget *g = adw_preferences_group_new();
                adw_preferences_group_set_title(ADW_PREFERENCES_GROUP(g), sec.title);
                for (JsonObject *d : list)
                    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), deviceRow(d));
                if (squeeze && list.empty()) {
                    const bool on = jbool(sb, "enabled");
                    if (!on && jbool(sb, "activity")) {
                        GtkWidget *row = adw_action_row_new();
                        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), "Roon's Squeezebox support conflicts with LMS. Make sure that LMS is turned off before turning on Squeezebox Support.");
                        adw_action_row_set_title_lines(ADW_ACTION_ROW(row), 0);
                        adw_action_row_add_suffix(ADW_ACTION_ROW(row), sui::rowButton("Enable Squeezebox support", [] { S().call("coreSetEnableSqueezebox", J{{"on", true}}); }));
                        adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), row);
                    } else if (on) {
                        GtkWidget *row = adw_action_row_new();
                        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), "Searching for Squeezebox devices");
                        adw_action_row_set_subtitle(ADW_ACTION_ROW(row), "If you don't see your Squeezebox devices here, make sure that LMS is turned off.");
                        adw_action_row_add_prefix(ADW_ACTION_ROW(row), adw_spinner_new());
                        adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), row);
                    } else {
                        g_object_ref_sink(g);
                        g_object_unref(g);
                        continue;
                    }
                }
                if (hq && hqSupported) {
                    GtkWidget *addBtn = gtk_button_new_with_label("Add HQPlayer");
                    addClasses(addBtn, {"flat"});
                    gtk_widget_set_name(addBtn, "audio-add-hqplayer");
                    onClick(addBtn, addHqPlayer);
                    adw_preferences_group_set_header_suffix(ADW_PREFERENCES_GROUP(g), addBtn);
                }
                add(g);
            }
        });
    };
    g_rebuild = rebuild;
    onDestroy(page, [] { g_rebuild = nullptr; });
    S().watchMany(page, {"audioDevices", "internalLink", "currentZoneId", "serverSettings"}, rebuild);
}

namespace {
const bool kShotHooks = [] {
    pageShotHooks()["addhqplayer"] = [] {
        addHqPlayer();
        return (GtkWidget *)nullptr;
    };
    return true;
}();
} // namespace

} // namespace loom::gtk
