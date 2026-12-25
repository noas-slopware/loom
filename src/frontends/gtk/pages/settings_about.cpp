// Settings > About (settings_about.broo) and Keyboard shortcuts (settings_shortcuts_pane): the Roon Server card with
// its update mode and device info, one card per Roon Bridge, Roon's links and legal links, and this app's own about.
#include "settings.h"
#include "../shell.h"
#include "../weblinks.h"
#include "base/HostEnvironment.h"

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
    groupSuffix(g, refresh);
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

} // namespace

GtkWidget *aboutTab()
{
    if (st().feature("coreAdmin"))
        st().call("roonBridgesRefresh");
    GtkWidget *page = adw_preferences_page_new();
    if (st().feature("coreAdmin")) {
        serverVersionGroup(page);
        bridgeCards(page);
    }
    GtkWidget *loom = group(page, app().name());
    GtkWidget *row = actionRow(std::string("About ") + app().name(), "Version " LOOM_VERSION ", credits and licenses");
    adw_action_row_add_suffix(ADW_ACTION_ROW(row), gtk_image_new_from_icon_name("go-next-symbolic"));
    gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), TRUE);
    gtk_widget_set_name(row, "about-loom");
    on(row, "activated", [] { showAbout(); });
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(loom), row);
    // AppImages only: nothing else tells their users about a new version.
    if (const std::string release = base::appImageRelease(); !release.empty()) {
        st().call("loomReleaseCheck", J{{"current", release}});
        dynamicRows(loom, {"loomRelease"}, [release](std::vector<GtkWidget *> &rows) {
            JsonObject *news = st().propObj("loomRelease");
            const auto bare = [](const std::string &tag) { return tag.starts_with('v') ? tag.substr(1) : tag; };
            const std::string newest = jstr(news, "newest"), url = jstr(news, "url");
            if (newest.empty() || url.empty())
                return;
            GtkWidget *r = actionRow("Loom " + bare(newest) + " is available", "You have " + bare(release) + ". Open the download page");
            adw_action_row_add_suffix(ADW_ACTION_ROW(r), gtk_image_new_from_icon_name("go-next-symbolic"));
            gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(r), TRUE);
            gtk_widget_set_name(r, "about-new-version");
            on(r, "activated", [url] { app().openUri(url); });
            rows.push_back(r);
        });
    }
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
        const std::string a = k.accel;
        if ((a == "<Control>y" && !st().feature("history")) || (a == "<Control>b" && !st().feature("bookmarks")))
            continue;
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
