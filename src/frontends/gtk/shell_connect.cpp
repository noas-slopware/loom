// Roon's connection windows and small shell helpers (login.broo win_choosebroker / win_localserver_disconnected, ui.broo win_spinner,
// main.broo gesture_*_desktop_button, tooltip_objects.broo tooltip_with_keys): the "Connect to your Roon Server" screen with a card
// per Core (`cores`, `chooseCore`), "Looking for your Roon Server" while none is found, "Waiting for your Roon Server" when the chosen
// one does not answer, the busy spinner window, the back / forward arrows at the window's edges and tooltips with key caps.
#include "shell.h"

#include "pages/settings.h"
#include "widgets.h"

#include <adwaita.h>

#include <algorithm>

namespace loom::gtk {

namespace {

Store &S() { return app().store; }

GtkWidget *link(const std::string &text, const std::string &url, const char *name)
{
    GtkWidget *b = gtk_button_new_with_label(text.c_str());
    addClasses(b, {"flat", "accent"});
    gtk_widget_set_halign(b, GTK_ALIGN_CENTER);
    gtk_widget_set_name(b, name);
    onClick(b, [url] { app().openUri(url); });
    return b;
}

void fillConnect(GtkWidget *holder)
{
    clearChildren(holder);
    JsonArray *cores = S().propArr("cores");
    const std::string coreId = S().propStr("coreId"), link_ = S().propStr("internalLink");
    const bool phone = windowCollapsed();
    AdwStatusPage *sp = ADW_STATUS_PAGE(adw_status_page_new());
    GtkWidget *box = vbox(12);
    gtk_widget_set_halign(box, GTK_ALIGN_CENTER);
    gtk_widget_set_size_request(box, phone ? 320 : 420, -1);
    if (!coreId.empty() && !jlen(cores)) {
        // win_localserver_disconnected: the chosen Core does not answer
        adw_status_page_set_title(sp, "Waiting for your Roon Server");
        adw_status_page_set_description(sp, "Your Roon Server doesn't seem to be running.");
        GtkWidget *spin = adw_spinner_new();
        gtk_widget_set_size_request(spin, 32, 32);
        gtk_box_append(GTK_BOX(box), spin);
        GtkWidget *other = gtk_button_new_with_label("Select a different Roon Server");
        addClasses(other, {"flat", "accent"});
        gtk_widget_set_name(other, "connect-select-other");
        onClick(other, [] { openSettings("core"); });
        gtk_box_append(GTK_BOX(box), other);
        gtk_box_append(GTK_BOX(box), link("Need help?", "http://go.roonlabs.com/Roon/localroonserverhelp", "connect-need-help"));
    } else if (!jlen(cores)) {
        adw_status_page_set_title(sp, "Looking for your Roon Server");
        adw_status_page_set_description(sp, "Roon Server is required to proceed. Make sure your Roon Server is powered on and connected to your network.");
        GtkWidget *spin = adw_spinner_new();
        gtk_widget_set_size_request(spin, 32, 32);
        gtk_box_append(GTK_BOX(box), spin);
        GtkWidget *help = gtk_button_new_with_label("Need help finding your Roon Server?");
        addClasses(help, {"flat", "accent"});
        gtk_widget_set_name(help, "connect-need-help-finding");
        onClick(help, [] { openNeedHelpFindingCore(); });
        gtk_box_append(GTK_BOX(box), help);
    } else {
        adw_status_page_set_title(sp, "Connect to your Roon Server");
        adw_status_page_set_description(sp, "The Roon Server is the brain of your Roon system. It manages your Audio devices, music library, and any Roon Remotes on your network.");
        GtkWidget *list = gtk_list_box_new();
        gtk_list_box_set_selection_mode(GTK_LIST_BOX(list), GTK_SELECTION_NONE);
        gtk_widget_add_css_class(list, "boxed-list");
        gtk_widget_set_name(list, "connect-cores");
        for (guint i = 0; i < jlen(cores); ++i) {
            JsonObject *c = jat(cores, i);
            const std::string id = jstr(c, "id");
            GtkWidget *row = adw_action_row_new();
            adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
            adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), (jstr(c, "name").empty() ? id : jstr(c, "name")).c_str());
            std::string sub;
            if (!jstr(c, "version").empty())
                sub = "Version " + jstr(c, "version");
            if (!jstr(c, "osVersion").empty())
                sub += (sub.empty() ? "" : "\n") + jstr(c, "osVersion");
            const std::string ip = !jstr(c, "ipAddress").empty() ? jstr(c, "ipAddress") : jstr(c, "host");
            if (!ip.empty())
                sub += (sub.empty() ? "/" : "\n/") + ip;
            // the status line (SH-71): loomd probes every discovered Core; the chosen one follows the live link
            std::string status = jstr(c, "statusText");
            if (id == coreId)
                status = link_ == "connected" ? "Ready" : link_ == "connecting" ? "Connecting..." : "Initializing...";
            if (!status.empty())
                sub += (sub.empty() ? "" : "\n") + status;
            if (jstr(c, "status") == "connectionFailed" && id != coreId && jint(c, "lastSeenMs", 0) > 0) {
                const gint64 secs = std::max<gint64>(0, (g_get_real_time() / 1000 - jint(c, "lastSeenMs", 0)) / 1000);
                auto n = [](gint64 v, const char *unit) { return std::to_string(v) + " " + unit + (v == 1 ? "" : "s") + " ago"; };
                const std::string ago = secs < 60 ? n(secs, "second") : secs < 3600 ? n(secs / 60, "minute") : secs < 86400 ? n(secs / 3600, "hour") : n(secs / 86400, "day");
                sub += "\nLast seen " + ago;
            }
            adw_action_row_set_subtitle(ADW_ACTION_ROW(row), sub.c_str());
            adw_action_row_add_prefix(ADW_ACTION_ROW(row), gtk_image_new_from_icon_name("network-server-symbolic"));
            adw_action_row_add_suffix(ADW_ACTION_ROW(row), gtk_image_new_from_icon_name("go-next-symbolic"));
            gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), TRUE);
            gtk_widget_set_name(row, ("connect-core-" + std::to_string(i)).c_str());
            on(row, "activated", [id] { S().call("chooseCore", J{{"id", id}}); });
            gtk_list_box_append(GTK_LIST_BOX(list), row);
        }
        gtk_box_append(GTK_BOX(box), list);
        GtkWidget *help = gtk_button_new_with_label("Need help finding your Roon Server?");
        addClasses(help, {"flat", "accent"});
        onClick(help, [] { openNeedHelpFindingCore(); });
        gtk_box_append(GTK_BOX(box), help);
    }
    // login.broo:1377: "Configure Roon OS devices"
    GtkWidget *ros = gtk_button_new_with_label("Configure Roon OS devices");
    addClasses(ros, {"flat", "accent"});
    gtk_widget_set_name(ros, "connect-roonos");
    onClick(ros, [] { sui::openFindRoonOs(); });
    gtk_box_append(GTK_BOX(box), ros);
    // "Are you new to Roon?" and, on a phone, Roon ARC
    GtkWidget *tile = gtk_button_new();
    addClasses(tile, {"card"});
    GtkWidget *tb = vbox(2);
    setMargins(tb, 12);
    gtk_box_append(GTK_BOX(tb), label("Are you new to Roon?", {"heading"}));
    gtk_box_append(GTK_BOX(tb), label("Set up your Roon Server to get started", {"dim-label"}));
    gtk_button_set_child(GTK_BUTTON(tile), tb);
    gtk_widget_set_name(tile, "connect-new-to-roon");
    onClick(tile, [] { app().openUri("https://go.roonlabs.com/Roon/onboarding_new_user"); });
    gtk_box_append(GTK_BOX(box), tile);
    if (phone) {
        GtkWidget *arc = vbox(6);
        gtk_box_append(GTK_BOX(arc), label("Hitting the road?", {"heading"}, 0.5f));
        GtkWidget *t = label("Download Roon ARC to access your library from anywhere.", {"dim-label"}, 0.5f);
        gtk_label_set_wrap(GTK_LABEL(t), TRUE);
        gtk_box_append(GTK_BOX(arc), t);
        GtkWidget *row = hbox(8);
        gtk_widget_set_halign(row, GTK_ALIGN_CENTER);
        gtk_box_append(GTK_BOX(row), link("App Store", "https://go.roonlabs.com/Roon/ARC_appstore", "connect-arc-appstore"));
        gtk_box_append(GTK_BOX(row), link("Google Play", "https://go.roonlabs.com/Roon/ARC_playstore", "connect-arc-playstore"));
        gtk_box_append(GTK_BOX(arc), row);
        gtk_box_append(GTK_BOX(box), arc);
    }
    adw_status_page_set_child(sp, box);
    gtk_box_append(GTK_BOX(holder), GTK_WIDGET(sp));
}

GtkWidget *g_busy = nullptr;

} // namespace

// The chooser / waiting screen over the pages: before the first connection, after Roon's short grace period.
GtkWidget *connectScreen()
{
    GtkWidget *screen = vbox(0);
    addClasses(screen, {"shell-screen"});
    gtk_widget_set_name(screen, "connect-screen");
    gtk_widget_set_visible(screen, FALSE);
    auto *timer = new guint(0);
    auto update = [screen, timer] {
        const bool connected = S().propStr("internalLink") == "connected";
        if (connected || shellWasConnected() || jbool(S().propObj("coreVersionMismatch"), "active")) {
            if (*timer) {
                g_source_remove(*timer);
                *timer = 0;
            }
            gtk_widget_set_visible(screen, FALSE);
            return;
        }
        fillConnect(screen);
        if (!gtk_widget_get_visible(screen) && !*timer) {
            auto *ctx = new std::pair<GtkWidget *, guint *>(screen, timer);
            *timer = g_timeout_add_full(G_PRIORITY_DEFAULT, 4000, +[](gpointer d) -> gboolean {
                auto *c = static_cast<std::pair<GtkWidget *, guint *> *>(d);
                *c->second = 0;
                if (S().propStr("internalLink") != "connected" && !shellWasConnected())
                    gtk_widget_set_visible(c->first, TRUE);
                return G_SOURCE_REMOVE;
            }, ctx, +[](gpointer d) { delete static_cast<std::pair<GtkWidget *, guint *> *>(d); });
        }
    };
    S().watchMany(screen, {"internalLink", "cores", "coreId", "coreVersionMismatch"}, update);
    onCollapsedChanged(screen, update);
    return screen;
}

// win_spinner: Roon's busy window with its text ("Creating...", "Deleting...", ...); it closes when `untilProp` changes next
// (the Core's answer) or after 10 s.
void busySpinner(const std::string &text, const char *untilProp)
{
    if (g_busy)
        adw_dialog_force_close(ADW_DIALOG(g_busy));
    AdwDialog *d = adw_dialog_new();
    adw_dialog_set_can_close(d, TRUE);
    adw_dialog_set_content_width(d, 220);
    GtkWidget *box = vbox(12);
    setMargins(box, 24);
    GtkWidget *spin = adw_spinner_new();
    gtk_widget_set_size_request(spin, 40, 40);
    gtk_box_append(GTK_BOX(box), spin);
    gtk_box_append(GTK_BOX(box), label(text, {"heading"}, 0.5f));
    adw_dialog_set_child(d, box);
    g_busy = GTK_WIDGET(d);
    on(d, "closed", [] { g_busy = nullptr; });
    S().watch(box, untilProp, [d] { adw_dialog_close(d); }, false);
    g_timeout_add_seconds_full(G_PRIORITY_DEFAULT, 10, +[](gpointer w) -> gboolean {
        if (g_busy == w)
            adw_dialog_close(ADW_DIALOG(w));
        return G_SOURCE_REMOVE;
    }, g_object_ref(d), g_object_unref);
    app().present(d);
}

// gesture_left_desktop_button / gesture_right_desktop_button: arrows that show at the window's edges under the pointer.
void installEdgeArrows(GtkWidget *overlay)
{
    GtkWidget *left = iconButton("go-previous-symbolic", "Back", {"osd", "circular"});
    GtkWidget *right = iconButton("go-next-symbolic", "Forward", {"osd", "circular"});
    gtk_widget_set_name(left, "edge-back");
    gtk_widget_set_name(right, "edge-forward");
    for (GtkWidget *b : {left, right}) {
        gtk_widget_set_valign(b, GTK_ALIGN_CENTER);
        setMargins(b, 10);
        gtk_widget_set_visible(b, FALSE);
        gtk_overlay_add_overlay(GTK_OVERLAY(overlay), b);
    }
    gtk_widget_set_halign(left, GTK_ALIGN_START);
    gtk_widget_set_halign(right, GTK_ALIGN_END);
    onClick(left, [] { app().back(); });
    onClick(right, [] { app().forward(); });
    GtkEventController *motion = gtk_event_controller_motion_new();
    gtk_event_controller_set_propagation_phase(motion, GTK_PHASE_CAPTURE);
    g_signal_connect_data(motion, "motion", cb(+[](GtkEventControllerMotion *m, double x, double, gpointer ud) {
        auto *bs = static_cast<std::pair<GtkWidget *, GtkWidget *> *>(ud);
        GtkWidget *w = gtk_event_controller_get_widget(GTK_EVENT_CONTROLLER(m));
        const int width = gtk_widget_get_width(w);
        GListModel *stack = adw_navigation_view_get_navigation_stack(app().nav);
        const bool canBack = g_list_model_get_n_items(stack) > 1;
        g_object_unref(stack);
        gtk_widget_set_visible(bs->first, canBack && x < 56);
        gtk_widget_set_visible(bs->second, !app().forwardStack.empty() && x > width - 56);
    }), new std::pair<GtkWidget *, GtkWidget *>(left, right), +[](gpointer d, GClosure *) { delete static_cast<std::pair<GtkWidget *, GtkWidget *> *>(d); },
                          GConnectFlags(0));
    g_signal_connect_data(motion, "leave", cb(+[](GtkEventControllerMotion *, gpointer ud) {
        auto *bs = static_cast<std::pair<GtkWidget *, GtkWidget *> *>(ud);
        gtk_widget_set_visible(bs->first, FALSE);
        gtk_widget_set_visible(bs->second, FALSE);
    }), new std::pair<GtkWidget *, GtkWidget *>(left, right), +[](gpointer d, GClosure *) { delete static_cast<std::pair<GtkWidget *, GtkWidget *> *>(d); },
                          GConnectFlags(0));
    gtk_widget_add_controller(overlay, motion);
}

// tooltip_with_keys: the text and Roon's key caps ("⌘" is Ctrl here).
void keyTooltip(GtkWidget *w, const std::string &text, std::initializer_list<const char *> keys)
{
    std::string markup = esc(text);
    if (keys.size())
        markup += "   ";
    for (const char *k : keys)
        markup += std::string(" <span font_family=\"monospace\" size=\"small\" bgcolor=\"#808080\" bgalpha=\"30%\"> ") + esc(k) + " </span>";
    gtk_widget_set_tooltip_markup(w, markup.c_str());
}

void setKeyTip(GtkWidget *w, const std::string &text)
{
    const size_t open = text.rfind(" (");
    if (open == std::string::npos || text.back() != ')') {
        gtk_widget_set_tooltip_text(w, text.c_str());
        return;
    }
    const std::string name = text.substr(0, open), keys = text.substr(open + 2, text.size() - open - 3);
    if (keys != "Space" && keys != "/" && keys.rfind("Ctrl+", 0) != 0) {
        gtk_widget_set_tooltip_text(w, text.c_str());
        return;
    }
    std::string markup = esc(name) + "   ";
    size_t at = 0;
    while (true) {
        const size_t plus = keys.find('+', at);
        std::string k = keys.substr(at, plus == std::string::npos ? std::string::npos : plus - at);
        if (k == "Up")
            k = "\u2191";
        else if (k == "Down")
            k = "\u2193";
        else if (k == "Space")
            k = "Spacebar";
        markup += std::string(" <span font_family=\"monospace\" size=\"small\" bgcolor=\"#808080\" bgalpha=\"30%\"> ") + esc(k) + " </span>";
        if (plus == std::string::npos)
            break;
        at = plus + 1;
    }
    gtk_widget_set_tooltip_markup(w, markup.c_str());
}

} // namespace loom::gtk
