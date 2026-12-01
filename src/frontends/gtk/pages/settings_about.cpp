// Settings > About (settings_about.broo) and Keyboard shortcuts (settings_shortcuts_pane): the Roon Server card with
// its update mode and device info, one card per Roon Bridge, Roon's links and legal links, and this app's own about.
#include "settings.h"
#include "../shell.h"
#include "../weblinks.h"

#include <adwaita.h>

namespace loom::gtk {
namespace sui {

namespace {

void bridgeCards(GtkWidget *page)
{
    GtkWidget *g = group(page, "Roon Bridge");
    gtk_widget_set_name(g, "about-bridges");
    GtkWidget *refresh = iconButton("view-refresh-symbolic", "Refresh", {"flat", "circular"});
    gtk_widget_set_name(refresh, "about-bridges-refresh");
    onClick(refresh, [] { st().call("roonBridgesRefresh"); });
    adw_preferences_group_set_header_suffix(ADW_PREFERENCES_GROUP(g), refresh);
    dynamicRows(g, {"roonBridges"}, [](std::vector<GtkWidget *> &rows) {
        JsonObject *rb = st().propObj("roonBridges");
        JsonArray *items = jarr(rb, "items");
        if (!jlen(items)) {
            rows.push_back(actionRow(jbool(rb, "searching") ? "Searching for Roon Bridges..." : "No Roon Bridges found on your network."));
            return;
        }
        for (guint i = 0; i < jlen(items); ++i) {
            JsonObject *b = jat(items, i);
            JsonObject *u = jobj(b, "updates");
            const std::string uid = jstr(b, "uniqueId");
            std::string sub = "Version " + jstr(jobj(u, "currentVersion"), "displayValue");
            const std::string status = jstr(u, "status");
            sub += "\n" + std::string(status == "upToDate" ? "You have the latest version installed."
                                      : status == "available" ? "An update is ready to be downloaded."
                                      : status == "pending"   ? "An update is awaiting relaunch."
                                      : status == "checking"  ? "Checking for an update"
                                      : status == "downloading" ? "Downloading"
                                      : status == "installing"  ? "Installing"
                                      : status == "error"       ? "There was an error checking for an update." : "");
            GtkWidget *row = actionRow(jstr(b, "machineName") + " (" + jstr(b, "ipAddress") + ")", sub);
            adw_action_row_set_subtitle_lines(ADW_ACTION_ROW(row), 0);
            adw_action_row_add_prefix(ADW_ACTION_ROW(row), gtk_image_new_from_icon_name("network-server-symbolic"));
            gtk_widget_set_name(row, "about-bridge");
            if (!jstr(u, "changeLogUrl").empty())
                adw_action_row_add_suffix(ADW_ACTION_ROW(row), webButton("Read Change Log", jstr(u, "changeLogUrl")));
            if (jbool(u, "installVisible")) {
                GtkWidget *ib = rowButton("Click here to install", [uid] { st().call("roonBridgeUpdate", J{{"uniqueId", uid}, {"action", "install"}}); }, {"suggested-action"});
                gtk_widget_set_name(ib, "about-bridge-install");
                adw_action_row_add_suffix(ADW_ACTION_ROW(row), ib);
            }
            if (jbool(u, "relaunchVisible")) {
                GtkWidget *rb2 = rowButton("Click here to relaunch", [uid] { st().call("roonBridgeUpdate", J{{"uniqueId", uid}, {"action", "relaunch"}}); }, {"suggested-action"});
                gtk_widget_set_name(rb2, "about-bridge-relaunch");
                adw_action_row_add_suffix(ADW_ACTION_ROW(row), rb2);
            }
            auto keep = std::make_shared<J>(b);
            adw_action_row_add_suffix(ADW_ACTION_ROW(row), deviceInfoButton([keep] {
                JsonObject *o = keep->obj();
                return std::vector<std::pair<std::string, std::string>>{{"Unique ID", jstr(o, "uniqueId")},
                                                                        {"IP address", jstr(o, "ipAddress")},
                                                                        {"OS version", jstr(o, "osVersion")},
                                                                        {"Machine name", jstr(o, "machineName")}};
            }, {}));
            rows.push_back(row);
        }
    });
}

void linkTiles(GtkWidget *page)
{
    GtkWidget *g = group(page, "Roon");
    struct T {
        const char *title, *text, *url;
    };
    static const T tiles[] = {
        {"Roon", "Learn more about Roon’s features and how to get the most out of your listening.", "https://roonlabs.com"},
        {"Nucleus", "The silent, high-performance, power efficient Roon Server, designed by the Roon team.", "https://go.roonlabs.com/Roon/about-nucleus"},
        {"Roon ARC", "Download Roon ARC to access your library from anywhere.", "https://go.roonlabs.com/Roon/about-arc"},
        {"Roon Bridge", "Expand your Roon system by adding audio playback to your other devices.", "https://go.roonlabs.com/Roon/about-roonbridge"},
        {"ROCK", "Build your own Intel-based Roon Server using our do-it-yourself Roon OS installer.", "https://go.roonlabs.com/Roon/about-rock"},
        {"Roon Ready", "Learn about Roon’s streaming technology and the hundreds of products that use it.", "https://go.roonlabs.com/Roon/about-roonready"},
        {"Roon Tested", "Find out more about compatible audio devices from over 200 audio brands.", "https://go.roonlabs.com/Roon/about-roontested"},
        {"Partners", "Learn about hundreds of audio manufacturers that work with Roon.", "https://go.roonlabs.com/Roon/about-partners"},
    };
    for (const T &t : tiles) {
        GtkWidget *row = actionRow(t.title, t.text);
        adw_action_row_set_subtitle_lines(ADW_ACTION_ROW(row), 0);
        adw_action_row_add_suffix(ADW_ACTION_ROW(row), gtk_image_new_from_icon_name("adw-external-link-symbolic"));
        gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), TRUE);
        const std::string url = t.url;
        on(row, "activated", [url] { app().openUri(url); });
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), row);
    }
    GtkWidget *legal = group(page, nullptr);
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(legal), linkRow("Privacy policy", "https://go.roonlabs.com/Roon/privacypolicy"));
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(legal), linkRow("Terms and conditions", "https://go.roonlabs.com/Roon/termsconditions"));
}

} // namespace

GtkWidget *aboutTab()
{
    st().call("roonBridgesRefresh");
    GtkWidget *page = adw_preferences_page_new();
    serverVersionGroup(page);
    bridgeCards(page);
    GtkWidget *loom = group(page, "Loom");
    GtkWidget *row = actionRow("About Loom", "Version " LOOM_VERSION ", credits and licenses");
    adw_action_row_add_suffix(ADW_ACTION_ROW(row), gtk_image_new_from_icon_name("go-next-symbolic"));
    gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), TRUE);
    gtk_widget_set_name(row, "about-loom");
    on(row, "activated", [] { showAbout(); });
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(loom), row);
    linkTiles(page);
    return page;
}

// Roon's list, in its order, with the keys as this app binds them (Ctrl on Linux).
GtkWidget *shortcutsTab()
{
    GtkWidget *page = adw_preferences_page_new();
    GtkWidget *g = group(page, "Keyboard shortcuts");
    struct K {
        const char *accel, *text;
    };
    static const K keys[] = {
        {"<Control>e", "Show queue"},
        {"<Control>s", "Show Now playing"},
        {"<Control>slash", "Show MUSE"},
        {"<Control>y", "Show history"},
        {"<Control>comma", "Show settings"},
        {"<Control>i", "Open editor"},
        {"<Control>Left", "Go back to previous screen in your navigation history"},
        {"<Control>Right", "Go forward to next screen in your navigation history"},
        {"space", "Play/pause"},
        {"<Control>j", "Previous track"},
        {"<Control>k", "Next track"},
        {"<Control>Up", "Volume up"},
        {"<Control>Down", "Volume down"},
        {"<Control>m", "Toggle mute"},
        {"<Control>b", "Add bookmark"},
        {"<Control>f", "Search"},
        {"<Control>a", "Select all"},
        {"<Control>d", "DeSelect all"},
        {"F11", "Enter fullscreen mode"},
        {"<Control>t", "Stop music"},
        {"slash", "Filter (on music browsers)"},
        {"<Control>g", "Toggle focus (on music browsers)"},
    };
    for (const K &k : keys) {
        GtkWidget *row = actionRow(k.text);
        GtkWidget *sl = adw_shortcut_label_new(k.accel);
        gtk_widget_set_valign(sl, GTK_ALIGN_CENTER);
        adw_action_row_add_suffix(ADW_ACTION_ROW(row), sl);
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), row);
    }
    return page;
}

} // namespace sui
} // namespace loom::gtk
