// The Settings dialog: Roon's tab list in Roon's order (component_settings, settings.broo:3969) as a GNOME sidebar
// (AdwSidebar in an AdwNavigationSplitView, a list page at phone widths). Each tab is an AdwPreferencesPage built the
// first time it is shown; subpages push onto the content's navigation view.
#include "settings.h"

#include <cstring>

namespace loom::gtk {

namespace {
using namespace sui;

struct Tab {
    const char *id, *title, *icon;
};
// Roon's tabs (the Account tab is a sign-in surface; Quill API, Bits, Dev and Drops are Roon Labs' dev tabs).
const Tab kTabs[] = {
    {"general", "General", "preferences-system-symbolic"},
    {"storage", "Storage", "drive-harddisk-symbolic"},
    {"services", "Services", "network-workgroup-symbolic"},
    {"setup", "Setup", "applications-system-symbolic"},
    {"arc", "Roon ARC", "phone-symbolic"},
    {"profiles", "Profiles", "system-users-symbolic"},
    {"playactions", "Play actions", "media-playback-start-symbolic"},
    {"library", "Library", "folder-music-symbolic"},
    {"audio", "Audio", "audio-speakers-symbolic"},
    {"displays", "Displays", "video-display-symbolic"},
    {"backups", "Backups", "document-save-symbolic"},
    {"extensions", "Extensions", "application-x-addon-symbolic"},
    {"about", "About", "help-about-symbolic"},
    {"shortcuts", "Keyboard shortcuts", "preferences-desktop-keyboard-shortcuts-symbolic"},
};

struct Shell {
    AdwDialog *dlg = nullptr;
    GtkWidget *split = nullptr, *stack = nullptr, *title = nullptr;
    AdwNavigationView *nav = nullptr;
    AdwSidebar *sidebar = nullptr;
} g_shell;

int tabIndex(const std::string &id)
{
    for (size_t i = 0; i < std::size(kTabs); ++i)
        if (id == kTabs[i].id)
            return int(i);
    return -1;
}

GtkWidget *buildTab(const std::string &id)
{
    if (id == "storage")
        return storagePage();
    if (id == "services" || id == "setup" || id == "arc" || id == "library" || id == "backups")
        return serverTab(id);
    if (id == "playactions")
        return playActionsTab();
    if (id == "about")
        return aboutTab();
    if (id == "shortcuts")
        return shortcutsTab();
    return settingsTab(id);   // general, profiles, extensions, audio, displays
}

void showTab(int i)
{
    if (i < 0 || size_t(i) >= std::size(kTabs) || !g_shell.stack)
        return;
    const Tab &t = kTabs[i];
    GtkWidget *holder = gtk_stack_get_child_by_name(GTK_STACK(g_shell.stack), t.id);
    if (holder && !gtk_widget_get_first_child(holder)) {
        GtkWidget *page = buildTab(t.id);
        gtk_widget_set_vexpand(page, TRUE);
        gtk_box_append(GTK_BOX(holder), page);
    }
    adw_navigation_view_pop_to_tag(g_shell.nav, "tabs");
    gtk_stack_set_visible_child_name(GTK_STACK(g_shell.stack), t.id);
    adw_window_title_set_title(ADW_WINDOW_TITLE(g_shell.title), t.title);
    if (adw_sidebar_get_selected(g_shell.sidebar) != guint(i))
        adw_sidebar_set_selected(g_shell.sidebar, guint(i));
}

void buildDialog()
{
    AdwDialog *d = adw_dialog_new();
    g_shell.dlg = d;
    adw_dialog_set_title(d, "Settings");
    adw_dialog_set_content_width(d, 940);
    adw_dialog_set_content_height(d, 760);
    GtkWidget *bin = adw_breakpoint_bin_new();
    gtk_widget_set_size_request(bin, 360, 320);
    g_shell.split = adw_navigation_split_view_new();
    adw_navigation_split_view_set_min_sidebar_width(ADW_NAVIGATION_SPLIT_VIEW(g_shell.split), 220);
    adw_navigation_split_view_set_max_sidebar_width(ADW_NAVIGATION_SPLIT_VIEW(g_shell.split), 260);
    AdwBreakpoint *bp = adw_breakpoint_new(adw_breakpoint_condition_parse("max-width: 640sp"));
    GValue yes = G_VALUE_INIT;
    g_value_init(&yes, G_TYPE_BOOLEAN);
    g_value_set_boolean(&yes, TRUE);
    adw_breakpoint_add_setter(bp, G_OBJECT(g_shell.split), "collapsed", &yes);
    adw_breakpoint_bin_add_breakpoint(ADW_BREAKPOINT_BIN(bin), bp);

    // sidebar: Roon's tab list
    g_shell.sidebar = ADW_SIDEBAR(adw_sidebar_new());
    gtk_widget_set_name(GTK_WIDGET(g_shell.sidebar), "settings-tabs");
    AdwSidebarSection *sec = adw_sidebar_section_new();
    for (const Tab &t : kTabs) {
        AdwSidebarItem *it = adw_sidebar_item_new(t.title);
        adw_sidebar_item_set_icon_name(it, t.icon);
        adw_sidebar_section_append(sec, it);
    }
    adw_sidebar_append(g_shell.sidebar, sec);
    g_signal_connect(g_shell.sidebar, "activated", cb(+[](AdwSidebar *, guint index, gpointer) {
        showTab(int(index));
        adw_navigation_split_view_set_show_content(ADW_NAVIGATION_SPLIT_VIEW(g_shell.split), TRUE);
    }), nullptr);
    // the list becomes a page of rows once the dialog is narrow (GNOME's sidebar page mode)
    g_signal_connect(g_shell.split, "notify::collapsed", cb(+[](GObject *o, GParamSpec *, gpointer) {
        adw_sidebar_set_mode(g_shell.sidebar, adw_navigation_split_view_get_collapsed(ADW_NAVIGATION_SPLIT_VIEW(o)) ? ADW_SIDEBAR_MODE_PAGE : ADW_SIDEBAR_MODE_SIDEBAR);
    }), nullptr);
    GtkWidget *stv = adw_toolbar_view_new();
    GtkWidget *shdr = adw_header_bar_new();
    GtkWidget *help = iconButton("help-about-symbolic", "How can we help?", {"flat"});
    gtk_widget_set_name(help, "settings-help");
    onClick(help, [] { settingsHelpDialog(); });
    adw_header_bar_pack_start(ADW_HEADER_BAR(shdr), help);
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(stv), shdr);
    GtkWidget *ssw = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(ssw), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(ssw), GTK_WIDGET(g_shell.sidebar));
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(stv), ssw);
    adw_navigation_split_view_set_sidebar(ADW_NAVIGATION_SPLIT_VIEW(g_shell.split), adw_navigation_page_new(stv, "Settings"));

    // content: the tabs in a stack, under a navigation view for the subpages
    g_shell.stack = gtk_stack_new();
    gtk_stack_set_transition_type(GTK_STACK(g_shell.stack), GTK_STACK_TRANSITION_TYPE_CROSSFADE);
    for (const Tab &t : kTabs) {
        GtkWidget *holder = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
        gtk_stack_add_named(GTK_STACK(g_shell.stack), holder, t.id);
    }
    GtkWidget *ctv = adw_toolbar_view_new();
    GtkWidget *hdr = adw_header_bar_new();
    g_shell.title = adw_window_title_new("Settings", "");
    adw_header_bar_set_title_widget(ADW_HEADER_BAR(hdr), g_shell.title);
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(ctv), hdr);
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(ctv), g_shell.stack);
    AdwNavigationPage *root = adw_navigation_page_new_with_tag(ctv, "Settings", "tabs");
    g_shell.nav = ADW_NAVIGATION_VIEW(adw_navigation_view_new());
    adw_navigation_view_add(g_shell.nav, root);
    adw_navigation_split_view_set_content(ADW_NAVIGATION_SPLIT_VIEW(g_shell.split), adw_navigation_page_new(GTK_WIDGET(g_shell.nav), "Settings"));
    setNav(g_shell.nav);

    adw_breakpoint_bin_set_child(ADW_BREAKPOINT_BIN(bin), g_shell.split);
    adw_dialog_set_child(d, bin);
    g_signal_connect(d, "closed", cb(+[](AdwDialog *, gpointer) {
        g_shell = Shell{};
        setDialog(nullptr);
        setNav(nullptr);
    }), nullptr);
    setDialog(d);
}

// Old names still in use (alerts, links): "core" was the Roon page.
std::string tabFor(const std::string &page, const std::string &sub)
{
    if (page == "core") {
        if (sub == "backups" || sub == "library" || sub == "services" || sub == "setup" || sub == "arc")
            return sub;
        if (sub == "authorizations")
            return "extensions";
        if (sub == "skipped" || sub == "import" || sub == "unmergeArtists" || sub == "unmergeWorks" || sub == "genreMappings")
            return "library";
        return "general";
    }
    return page.empty() ? "general" : page;
}

} // namespace

namespace sui {
namespace {
AdwNavigationView *g_nav = nullptr;
}

// dialog_settings_help: "How can we help?" with Roon's support search and its two links.
void settingsHelpDialog()
{
    AdwDialog *d = adw_dialog_new();
    adw_dialog_set_title(d, "How can we help?");
    adw_dialog_set_content_width(d, 420);
    GtkWidget *tv = adw_toolbar_view_new();
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), adw_header_bar_new());
    GtkWidget *page = adw_preferences_page_new();
    GtkWidget *g = group(page, nullptr);
    GtkWidget *search = adw_entry_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(search), "Search");
    adw_entry_row_set_show_apply_button(ADW_ENTRY_ROW(search), TRUE);
    gtk_widget_set_name(search, "settings-help-search");
    on(search, "apply", [search] {
        gchar *q = g_uri_escape_string(gtk_editable_get_text(GTK_EDITABLE(search)), nullptr, FALSE);
        app().openUri(std::string("https://go.roonlabs.com/Roon/searchsupport/") + q);
        g_free(q);
    });
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), search);
    GtkWidget *g2 = group(page, nullptr);
    struct L {
        const char *title, *text, *url;
    };
    for (const L &l : {L{"Roon help center", "Find help and learn more about Roon", "https://go.roonlabs.com/Roon/HelpCenter"},
                       L{"Roon community", "Get help from our support team and community of experts", "https://go.roonlabs.com/Roon/CommunitySupport"}}) {
        GtkWidget *r = actionRow(l.title, l.text);
        adw_action_row_add_suffix(ADW_ACTION_ROW(r), gtk_image_new_from_icon_name("adw-external-link-symbolic"));
        gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(r), TRUE);
        const std::string url = l.url;
        on(r, "activated", [url] { app().openUri(url); });
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(g2), r);
    }
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), page);
    adw_dialog_set_child(d, tv);
    presentOver(d);
}
void setNav(AdwNavigationView *nav) { g_nav = nav; }
void pushSubpage(AdwNavigationPage *page)
{
    if (g_nav)
        adw_navigation_view_push(g_nav, page);
}
} // namespace sui

GtkWidget *settingsDialogWidget() { return GTK_WIDGET(sui::dialog()); }

void openSettings(const std::string &where)
{
    const size_t slash = where.find('/');
    const std::string pageName = where.substr(0, slash), sub = slash == std::string::npos ? std::string() : where.substr(slash + 1);
    const bool fresh = sui::dialog() == nullptr;
    if (fresh) {
        buildDialog();
        sui::st().call("coreLoad");   // the server, backups, library and service props follow the Core from here
        app().present(g_shell.dlg);
    }
    const std::string tab = tabFor(pageName, sub);
    showTab(tabIndex(tab) >= 0 ? tabIndex(tab) : 0);
    if (!where.empty())
        adw_navigation_split_view_set_show_content(ADW_NAVIGATION_SPLIT_VIEW(g_shell.split), TRUE);
    if (sub.empty() || sub == tab)
        return;
    if (sub == "albumDisplay")
        sui::pushSubpage(sui::albumDisplayPage());
    else if (sub == "languages")
        sui::pushSubpage(sui::languagesPage());
    else if (sub == "editorial")
        sui::pushSubpage(sui::editorialPage());
    else if (sub == "authorizations")
        sui::pushSubpage(sui::authorizationsPage());
    else if (AdwNavigationPage *sp = sui::serverSubpage(sub))
        sui::pushSubpage(sp);
}

} // namespace loom::gtk
