// Roon's two onboarding wizards (login.broo:2068-2349, 3582-3948) as one dialog with three steps:
//   folders  win_wizard_folders: "Add your music" ("Where do you keep your music?" on a phone), the storage locations with
//            "Watch for music" (storageEnable / storageDisable), a remove button on the added ones (storageRemove), "Add folder"
//            (the Add dialog of Settings > Storage) and "You can add a storage location at any time."
//   services win_wizard_streaming: "Add a music service" / "Connect more services", the streaming services with "Log in".
//   audio    win_wizard_audio_devices: "Set up your Audio devices", the device list of Settings > Audio (This <device>,
//            Connected to Roon Server, Roon Ready, Roon Tested, Other network devices, Squeezebox, HQPlayer) and "Don't worry,
//            you can add audio devices at any time.", "Go back".
// loomd says when they are due (prop `onboarding`): the dialog then follows its step (`guided`). Opened by hand (Add Music >
// Setup wizard) it steps by itself.
#include "wizards.h"
#include "spacing.h"

#include "app.h"
#include "pages/lists.h"
#include "pages/settings.h"
#include "zones.h"
#include "sandbox.h"
#include "widgets.h"

#include <adwaita.h>

#include <memory>
#include <utility>

namespace loom::gtk {

namespace {

Store &S() { return app().store; }

struct Wizard {
    AdwDialog *dialog = nullptr;
    GtkWidget *stack = nullptr, *footer = nullptr, *folders = nullptr, *cont = nullptr, *back = nullptr, *skip = nullptr;
    std::string step;
    bool guided = false;
};

bool builtIn(JsonObject *l)
{
    const std::string t = jstr(l, "type");
    return t == "DefaultMusicFolder" || t == "ITunes" || t == "iTunes";
}

// Roon's names for the two built-in locations.
std::string locName(JsonObject *l)
{
    const std::string t = jstr(l, "type");
    if (t == "DefaultMusicFolder")
        return "Music folder";
    if (t == "ITunes" || t == "iTunes")
        return "iTunes music library";
    return jstr(l, "name").empty() ? jstr(l, "path") : jstr(l, "name");
}

void fillFolders(GtkWidget *page)
{
    // the page keeps its own groups so a storage change can rebuild them
    auto *groups = static_cast<std::vector<GtkWidget *> *>(g_object_get_data(G_OBJECT(page), "wiz-groups"));
    for (GtkWidget *g : *groups)
        adw_preferences_page_remove(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(g));
    groups->clear();
    auto add = [&](GtkWidget *g) {
        adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(g));
        groups->push_back(g);
    };
    GtkWidget *g = adw_preferences_group_new();
    adw_preferences_group_set_description(ADW_PREFERENCES_GROUP(g), "If you keep your music on a USB drive or NAS, click \"Add folder\" below to import your collection.");
    JsonArray *locs = jarr(S().propObj("storage"), "locations");
    for (guint i = 0; i < jlen(locs); ++i) {
        JsonObject *l = jat(locs, i);
        GtkWidget *row = adw_action_row_new();
        adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), locName(l).c_str());
        if (!jstr(l, "path").empty())
            adw_action_row_set_subtitle(ADW_ACTION_ROW(row), jstr(l, "path").c_str());
        adw_action_row_add_prefix(ADW_ACTION_ROW(row), gtk_image_new_from_icon_name(jstr(l, "type") == "CIFSShare" ? "folder-remote-symbolic" : "folder-music-symbolic"));
        const std::string oid = jstr(l, "oid");
        if (builtIn(l)) {
            if (jbool(l, "canEnableDisable", true)) {
                GtkWidget *check = gtk_check_button_new_with_label("Watch for music");
                gtk_widget_set_valign(check, GTK_ALIGN_CENTER);
                gtk_widget_set_name(check, jstr(l, "type") == "DefaultMusicFolder" ? "wizard-watch-music" : "wizard-watch-itunes");
                gtk_check_button_set_active(GTK_CHECK_BUTTON(check), jbool(l, "isEnabled"));
                on(check, "toggled", [check, oid] { S().call(gtk_check_button_get_active(GTK_CHECK_BUTTON(check)) ? "storageEnable" : "storageDisable", J{{"oid", oid}}); });
                adw_action_row_add_suffix(ADW_ACTION_ROW(row), check);
            }
        } else if (jbool(l, "canRemove")) {
            GtkWidget *rm = iconButton("list-remove-symbolic", "Remove", {"flat", "circular"});
            gtk_widget_set_name(rm, "wizard-remove");
            onClick(rm, [oid] { S().call("storageRemove", J{{"oid", oid}}); });
            adw_action_row_add_suffix(ADW_ACTION_ROW(row), rm);
        }
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), row);
    }
    add(g);
    GtkWidget *g2 = adw_preferences_group_new();
    GtkWidget *row = adw_action_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), "Add folder");
    adw_action_row_set_subtitle(ADW_ACTION_ROW(row), "Your files won't be moved or modified in any way");
    adw_action_row_add_prefix(ADW_ACTION_ROW(row), gtk_image_new_from_icon_name("folder-new-symbolic"));
    adw_action_row_add_suffix(ADW_ACTION_ROW(row), gtk_image_new_from_icon_name("go-next-symbolic"));
    gtk_widget_set_name(row, "wizard-add-folder");
    gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), TRUE);
    setRowActivate(row, [] { sui::openStorageForm(nullptr); });   // over this dialog, which goes on after it
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g2), row);
    add(g2);
}

std::shared_ptr<Wizard> g_guided;   // the open dialog that follows loomd's step

void show(Wizard *w, const std::string &step)
{
    w->step = step;
    const bool audio = step == "audio", services = step == "services";
    gtk_stack_set_visible_child_name(GTK_STACK(w->stack), step.c_str());
    adw_dialog_set_title(w->dialog, audio ? "Set up your Audio devices" : services ? (anyStreamingService() ? "Connect more services" : "Add a music service")
                                    : windowCollapsed() ? "Where do you keep your music?" : "Add your music");
    gtk_label_set_text(GTK_LABEL(w->footer), audio ? "Don't worry, you can add audio devices at any time." : services ? "You can always add a music service later."
                                             : "You can add a storage location at any time.");
    gtk_button_set_label(GTK_BUTTON(w->cont), audio ? "Finish" : services && !anyStreamingService() ? "Skip For Now" : "Continue");
    gtk_widget_set_visible(w->back, step != "folders");
    gtk_widget_set_visible(w->skip, w->guided);
}

void go(Wizard *w, bool next)
{
    if (w->guided) {
        S().call(next ? "onboardingNext" : "onboardingBack");
        return;
    }
    if (next && w->step == "audio") {
        adw_dialog_close(w->dialog);
        return;
    }
    show(w, w->step == "folders" ? "services" : w->step == "audio" ? "services" : next ? "audio" : "folders");
}

} // namespace

namespace {

std::shared_ptr<Wizard> openWizard(const std::string &step, bool guided)
{
    S().call("coreLoad");
    auto w = std::make_shared<Wizard>();
    w->guided = guided;
    w->dialog = adw_dialog_new();
    adw_dialog_set_content_width(w->dialog, 560);
    adw_dialog_set_content_height(w->dialog, 640);
    GtkWidget *tv = adw_toolbar_view_new();
    GtkWidget *bar = adw_header_bar_new();
    adw_header_bar_set_show_end_title_buttons(ADW_HEADER_BAR(bar), !guided);
    adw_dialog_set_can_close(w->dialog, !guided);
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), bar);

    w->stack = gtk_stack_new();
    gtk_stack_set_transition_type(GTK_STACK(w->stack), GTK_STACK_TRANSITION_TYPE_SLIDE_LEFT_RIGHT);
    GtkWidget *fp = adw_preferences_page_new();
    g_object_set_data_full(G_OBJECT(fp), "wiz-groups", new std::vector<GtkWidget *>, +[](gpointer p) { delete static_cast<std::vector<GtkWidget *> *>(p); });
    fillFolders(fp);
    S().watch(fp, "storage", [fp] { fillFolders(fp); });
    gtk_stack_add_named(GTK_STACK(w->stack), fp, "folders");
    GtkWidget *sv = adw_preferences_page_new();
    GtkWidget *list = adw_preferences_group_new();
    adw_preferences_group_set_description(ADW_PREFERENCES_GROUP(list), "Expand your library with millions of lossless albums from the artists you love. Discover new favorites, and add them to your library with a single click.");
    fillServiceLogins(list);
    adw_preferences_page_add(ADW_PREFERENCES_PAGE(sv), ADW_PREFERENCES_GROUP(list));
    gtk_stack_add_named(GTK_STACK(w->stack), sv, "services");
    GtkWidget *ap = adw_preferences_page_new();
    GtkWidget *intro = adw_preferences_group_new();
    adw_preferences_group_set_description(ADW_PREFERENCES_GROUP(intro), "Connect any supported Audio device to your local network or your Roon Server and they’ll automatically appear below.");
    adw_preferences_page_add(ADW_PREFERENCES_PAGE(ap), ADW_PREFERENCES_GROUP(intro));
    buildAudioDevicesPage(ap);   // pages/settings_audio.cpp: the same list as Settings > Audio
    gtk_stack_add_named(GTK_STACK(w->stack), ap, "audio");
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), w->stack);

    GtkWidget *bottom = vbox(sp::s);
    setMargins(bottom, sp::m);
    w->footer = label("", {"dim-label", "caption"}, 0.0f);
    gtk_label_set_wrap(GTK_LABEL(w->footer), TRUE);
    gtk_box_append(GTK_BOX(bottom), w->footer);
    GtkWidget *row = hbox(sp::s);
    gtk_widget_set_halign(row, GTK_ALIGN_END);
    w->skip = gtk_button_new_with_label("Skip setup");
    gtk_widget_add_css_class(w->skip, "flat");
    gtk_widget_set_name(w->skip, "wizard-skip");
    w->back = gtk_button_new_with_label("Go back");
    gtk_widget_set_name(w->back, "wizard-back");
    w->cont = gtk_button_new_with_label("Continue");
    addClasses(w->cont, {"suggested-action", "pill"});
    gtk_widget_set_name(w->cont, "wizard-continue");
    for (GtkWidget *b : {w->skip, w->back, w->cont})
        gtk_box_append(GTK_BOX(row), b);
    gtk_box_append(GTK_BOX(bottom), row);
    adw_toolbar_view_add_bottom_bar(ADW_TOOLBAR_VIEW(tv), bottom);
    adw_dialog_set_child(w->dialog, tv);
    g_object_set_data_full(G_OBJECT(w->dialog), "loom-wizard", new std::shared_ptr<Wizard>(w), +[](gpointer d) { delete static_cast<std::shared_ptr<Wizard> *>(d); });

    Wizard *p = w.get();   // the dialog keeps it
    onClick(w->cont, [p] { go(p, true); });
    onClick(w->back, [p] { go(p, false); });
    onClick(w->skip, [] { S().call("onboardingSkip"); });
    show(p, step == "audio" || step == "services" ? step : "folders");
    S().watch(tv, "serviceLogins", [p] { show(p, p->step); });   // "Skip For Now" becomes "Continue"
    adw_dialog_present(w->dialog, GTK_WIDGET(app().win));
    return w;
}

} // namespace

void openSetupWizard(const std::string &step) { openWizard(step, false); }

void followOnboarding()
{
    S().watch(app().win, "onboarding", [] {
        const std::string step = jstr(S().propObj("onboarding"), "step");
        const bool due = step == "folders" || step == "services" || step == "audio";
        if (due && g_guided)
            show(g_guided.get(), step);
        else if (due)
            g_guided = openWizard(step, true);
        else if (g_guided)
            adw_dialog_force_close(std::exchange(g_guided, nullptr)->dialog);
    });
}

} // namespace loom::gtk
