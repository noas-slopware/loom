// Roon's two onboarding wizards (login.broo:2068-2349, 3582-3948) as one dialog with two steps:
//   folders  win_wizard_folders: "Add your music" ("Where do you keep your music?" on a phone), the storage locations with
//            "Watch for music" (storageEnable / storageDisable), a remove button on the added ones (storageRemove), "Add folder"
//            (the Add dialog of Settings > Storage) and "You can add a storage location at any time."
//   audio    win_wizard_audio_devices: "Set up your Audio devices", the device list of Settings > Audio (This <device>,
//            Connected to Roon Server, Roon Ready, Roon Tested, Other network devices, Squeezebox, HQPlayer) and "Don't worry,
//            you can add audio devices at any time.", "Go back".
// Roon runs them when a Core is set up; Loom offers them once per Core that has no enabled music location (offerSetupWizard).
#include "wizards.h"
#include "spacing.h"

#include "app.h"
#include "pages/lists.h"
#include "pages/settings.h"
#include "zones.h"
#include "sandbox.h"
#include "widgets.h"

#include <adwaita.h>

namespace loom::gtk {

namespace {

Store &S() { return app().store; }

struct Wizard {
    AdwDialog *dialog = nullptr;
    GtkWidget *stack = nullptr, *footer = nullptr, *folders = nullptr, *cont = nullptr, *back = nullptr, *done = nullptr;
    AdwDialog *self() const { return dialog; }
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
    setRowActivate(row, [page] {
        if (GtkWidget *dlg = gtk_widget_get_ancestor(page, ADW_TYPE_DIALOG))
            adw_dialog_close(ADW_DIALOG(dlg));
        sui::openStorageForm(nullptr);
    });
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g2), row);
    add(g2);
}

void show(const std::shared_ptr<Wizard> &w, const std::string &step)
{
    const bool audio = step == "audio";
    gtk_stack_set_visible_child_name(GTK_STACK(w->stack), step.c_str());
    adw_dialog_set_title(w->dialog, audio ? "Set up your Audio devices" : windowCollapsed() ? "Where do you keep your music?" : "Add your music");
    gtk_label_set_text(GTK_LABEL(w->footer), audio ? "Don't worry, you can add audio devices at any time." : "You can add a storage location at any time.");
    gtk_widget_set_visible(w->cont, !audio);
    gtk_widget_set_visible(w->back, audio);
    gtk_widget_set_visible(w->done, audio);
}

} // namespace

void openSetupWizard(const std::string &step)
{
    auto w = std::make_shared<Wizard>();
    w->dialog = adw_dialog_new();
    adw_dialog_set_content_width(w->dialog, 560);
    adw_dialog_set_content_height(w->dialog, 640);
    GtkWidget *tv = adw_toolbar_view_new();
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), adw_header_bar_new());

    w->stack = gtk_stack_new();
    gtk_stack_set_transition_type(GTK_STACK(w->stack), GTK_STACK_TRANSITION_TYPE_SLIDE_LEFT_RIGHT);
    GtkWidget *fp = adw_preferences_page_new();
    g_object_set_data_full(G_OBJECT(fp), "wiz-groups", new std::vector<GtkWidget *>, +[](gpointer p) { delete static_cast<std::vector<GtkWidget *> *>(p); });
    fillFolders(fp);
    S().watch(fp, "storage", [fp] { fillFolders(fp); });
    gtk_stack_add_named(GTK_STACK(w->stack), fp, "folders");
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
    w->back = gtk_button_new_with_label("Go back");
    gtk_widget_set_name(w->back, "wizard-back");
    w->done = gtk_button_new_with_label("Done");
    addClasses(w->done, {"suggested-action", "pill"});
    gtk_widget_set_name(w->done, "wizard-done");
    w->cont = gtk_button_new_with_label("Continue");
    addClasses(w->cont, {"suggested-action", "pill"});
    gtk_widget_set_name(w->cont, "wizard-continue");
    for (GtkWidget *b : {w->back, w->done, w->cont})
        gtk_box_append(GTK_BOX(row), b);
    gtk_box_append(GTK_BOX(bottom), row);
    adw_toolbar_view_add_bottom_bar(ADW_TOOLBAR_VIEW(tv), bottom);
    adw_dialog_set_child(w->dialog, tv);

    onClick(w->cont, [w] { show(w, "audio"); });
    onClick(w->back, [w] { show(w, "folders"); });
    onClick(w->done, [w] { adw_dialog_close(w->dialog); });
    show(w, step == "audio" ? "audio" : "folders");
    adw_dialog_present(w->dialog, GTK_WIDGET(app().win));
}

// Once per Core: when it has music locations and none of them is enabled (a new Core), Roon's wizards start.
void offerSetupWizard()
{
    S().watchMany(app().win, {"internalLink", "coreId", "storage"}, [] {
        if (sandboxed() || S().propStr("internalLink") != "connected" || S().propStr("coreId").empty())
            return;
        JsonArray *locs = jarr(S().propObj("storage"), "locations");
        if (!jlen(locs))
            return;
        for (guint i = 0; i < jlen(locs); ++i)
            if (jbool(jat(locs, i), "isEnabled"))
                return;
        const std::string key = "offered-" + S().propStr("coreId");
        if (stateBool("wizard", key.c_str(), false))
            return;
        stateSetBool("wizard", key.c_str(), true);
        openSetupWizard("folders");
    });
}

} // namespace loom::gtk
