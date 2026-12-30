// Settings: an AdwPreferencesDialog in Roon's order. Roon (Core, profiles, extensions), General
// (browsing, album page, sort, Listen Later, streaming content) and Audio (desktop integration,
// the built-in output, audio outputs). Every row shows the current value of its prop and writes
// it back through setSetting or the Core's own call.
#include "settings.h"
#include "../spacing.h"
#include "lists.h"
#include "../player.h"
#include "../zones.h"

#include <algorithm>
#include <cmath>

namespace loom::gtk {

std::string clientTheme();   // "light" | "dark" | "" (follow the desktop)

namespace {
using namespace sui;

GtkWidget *newPage(const char *name, const char *title, const char *icon)
{
    GtkWidget *p = adw_preferences_page_new();
    adw_preferences_page_set_name(ADW_PREFERENCES_PAGE(p), name);
    adw_preferences_page_set_title(ADW_PREFERENCES_PAGE(p), title);
    adw_preferences_page_set_icon_name(ADW_PREFERENCES_PAGE(p), icon);
    return p;
}

// A page whose rows are built the first time it is on screen: the dialog holds four or five pages, and building every
// row of every one before the first frame is most of what opening Settings costs on a phone.
GtkWidget *lazyPage(const char *name, const char *title, const char *icon, std::function<void(GtkWidget *)> fill)
{
    GtkWidget *p = newPage(name, title, icon);
    auto *fn = new std::function<void(GtkWidget *)>(std::move(fill));
    g_object_set_data_full(G_OBJECT(p), "fill", fn, +[](gpointer d) { delete static_cast<std::function<void(GtkWidget *)> *>(d); });
    g_signal_connect(p, "map", cb(+[](GtkWidget *w, gpointer) {
        auto *f = static_cast<std::function<void(GtkWidget *)> *>(g_object_get_data(G_OBJECT(w), "fill"));
        if (!f)
            return;
        auto run = *f;
        g_object_set_data(G_OBJECT(w), "fill", nullptr);   // once
        run(w);
    }), nullptr);
    return p;
}

// Connected / waiting / offline, as a coloured word.
GtkWidget *linkChip(const std::string &state)
{
    static const struct {
        const char *state, *text, *cls;
    } map[] = {{"connected", "Connected", "success"}, {"connecting", "Connecting", "dim-label"}, {"pairing", "Waiting for Enable", "warning"},
               {"searching", "Looking for your Roon Server", "dim-label"}, {"offline", "Waiting for your Roon Server", "error"}};
    const char *text = nullptr, *cls = "error";
    for (const auto &m : map)
        if (state == m.state) {
            text = m.text;
            cls = m.cls;
        }
    GtkWidget *l = label(text ? text : state, {"heading", cls});
    gtk_widget_set_valign(l, GTK_ALIGN_CENTER);
    return l;
}

void chipInto(GtkWidget *row, const char *prop)
{
    GtkWidget *holder = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    adw_action_row_add_suffix(ADW_ACTION_ROW(row), holder);
    const std::string p = prop;
    st().watch(holder, p, [holder, p] {
        clearChildren(holder);
        gtk_box_append(GTK_BOX(holder), linkChip(st().propStr(p)));
    });
}

// --- Roon -----------------------------------------------------------------------------------
void coreGroup(GtkWidget *page)
{
    GtkWidget *g = group(page, "Roon Core");

    GtkWidget *core = actionRow("");
    GtkWidget *disconnect = rowButton("Disconnect", [] { st().call("disconnectCore"); }, {"flat"});   // ST-10
    gtk_widget_set_name(disconnect, "core-disconnect");
    adw_action_row_add_suffix(ADW_ACTION_ROW(core), disconnect);
    adw_action_row_add_suffix(ADW_ACTION_ROW(core), rowButton("Reconnect", [] { st().call("reconnect"); }));
    // The picture follows serverSettings.server.hardwareModel as Roon's does (Nucleus, NAD, Roon Optimized Core Kit, else
    // the generic one), drawn with the theme's own icons; Roon's "This <device>" heading is for an in-app Core only.
    GtkWidget *machine = gtk_image_new_from_icon_name("network-server-symbolic");
    gtk_image_set_pixel_size(GTK_IMAGE(machine), 32);
    gtk_widget_set_name(machine, "core-machine");
    adw_action_row_add_prefix(ADW_ACTION_ROW(core), machine);
    st().watchMany(core, {"coreName", "coreVersion", "internalLink", "serverSettings"}, [core, machine] {
        JsonObject *srv = jobj(st().propObj("serverSettings"), "server");
        std::string name = st().propStr("coreName");
        if (name.empty()) name = jstr(srv, "name");
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(core), name.empty() ? "No Core yet" : name.c_str());
        const std::string ver = st().propStr("coreVersion");
        std::string sub = jstr(srv, "ipAddress");
        if (!ver.empty()) sub += (sub.empty() ? "" : "\n") + ver;
        if (sub.empty() && st().propStr("internalLink") == "searching") sub = "Looking for your Roon Server";
        setSubtitle(core, sub);
        std::string model = jstr(srv, "hardwareModel");
        for (char &c : model) c = (char)std::tolower((unsigned char)c);
        const char *icon = "network-server-symbolic";
        if (model.find("nucleus") != std::string::npos) icon = "drive-harddisk-symbolic";
        else if (model.find("nad") != std::string::npos) icon = "audio-speakers-symbolic";
        else if (model.find("optimized") != std::string::npos || model.find("kit") != std::string::npos) icon = "computer-symbolic";
        gtk_image_set_from_icon_name(GTK_IMAGE(machine), icon);
        gtk_widget_set_tooltip_text(machine, jstr(srv, "hardwareModel").c_str());
    });
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), core);

    GtkWidget *acct = actionRow("Signed in as");
    GtkWidget *out = rowButton("Log out", [] {
        confirm("Log out of Roon?", "This signs your Roon Server out of its account, for every app that uses it. Nothing plays until someone logs in again.", "Log out", true,
                [] { st().call("accountSignOut"); });
    }, {"flat"});
    gtk_widget_set_name(out, "core-logout");
    adw_action_row_add_suffix(ADW_ACTION_ROW(acct), out);
    st().watch(acct, "serverSettings", [acct, out] {
        JsonObject *a = jobj(st().propObj("serverSettings"), "account");
        const std::string status = jstr(a, "status");
        const bool in = status == "LoggedIn";
        std::string who = jstr(a, "firstName");
        if (!jstr(a, "lastName").empty())
            who += (who.empty() ? "" : " ") + jstr(a, "lastName");
        if (!jstr(a, "email").empty())
            who += who.empty() ? jstr(a, "email") : " (" + jstr(a, "email") + ")";
        setSubtitle(acct, in ? who : status == "NoAccountConfigured" ? "No account configured" : status);
        gtk_widget_set_visible(out, in);
        gtk_widget_set_visible(acct, !status.empty());
    });
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), acct);

    GtkWidget *lib = actionRow("Connection", "Roon's own protocol, port 9332");
    chipInto(lib, "internalLink");
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), lib);

    GtkWidget *addr = actionRow("Core address");
    auto setAddress = [] {
        PromptOptions o;
        o.heading = "Need help finding your Roon Server?";
        o.body = "To connect to a Roon Server on another device, please check that:\n\nThis computer is connected to your network.\n\nThe other device is powered on and connected to your network.\n\nRoon is running on the other device.\n\nRoon on the other device is configured to accept Remote connections.\n\nIf you're sure everything else is working properly, you can also suggest an IP address or hostname for us to scan.";
        o.placeholder = "IP address or hostname   (ex. 1.2.3.4)";
        o.initial = st().propStr("manualCoreHost");
        o.confirm = "Scan";
        if (!o.initial.empty()) {
            o.extraLabel = "Clear";
            o.onExtra = [] { st().call("connectManualCore", J{{"host", ""}}); };
        }
        o.onConfirm = [](const std::string &host) { st().call("connectManualCore", J{{"host", host}}); };
        prompt(o);
    };
    adw_action_row_add_suffix(ADW_ACTION_ROW(addr), rowButton("Set IP", setAddress));
    st().watch(addr, "manualCoreHost", [addr] {
        const std::string h = st().propStr("manualCoreHost");
        setSubtitle(addr, h.empty() ? "Auto-detect (multicast / broadcast)" : h + " (manual unicast + auto-detect)");
    });
    gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(addr), TRUE);
    on(addr, "activated", setAddress);
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), addr);

    GtkWidget *cores = group(page, "Cores");
    GtkWidget *find = rowButton("Find Cores", [] { st().call("rescan"); }, {"flat"});
    groupSuffix(cores, find);
    dynamicRows(cores, {"cores", "coreId"}, [cores](std::vector<GtkWidget *> &rows) {
        JsonArray *arr = st().propArr("cores");
        adw_preferences_group_set_description(ADW_PREFERENCES_GROUP(cores), jlen(arr) ? nullptr : "No Roon Core found on this network yet.");
        for (guint i = 0; i < jlen(arr); ++i) {
            JsonObject *c = jat(arr, i);
            const std::string id = jstr(c, "id");
            const bool current = id == st().propStr("coreId");
            std::string sub = jstr(c, "host");
            if (!jstr(c, "version").empty())
                sub = jstr(c, "version") + " \u00b7 " + sub;
            GtkWidget *row = actionRow(jstr(c, "name").empty() ? id : jstr(c, "name"), sub);
            if (current) {
                adw_action_row_add_suffix(ADW_ACTION_ROW(row), checkMark());
            } else {
                gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), TRUE);
                on(row, "activated", [id] { st().call("chooseCore", J{{"id", id}}); });
            }
            rows.push_back(row);
        }
    });
}

void profilesGroup(GtkWidget *page)
{
    GtkWidget *g = group(page, "Profiles");
    dynamicRows(g, {"profiles", "profileId"}, [](std::vector<GtkWidget *> &rows) {
        JsonArray *arr = st().propArr("profiles");
        for (guint i = 0; i < jlen(arr); ++i) {
            JsonObject *p = jat(arr, i);
            const std::string id = jstr(p, "id");
            const bool current = id == st().propStr("profileId");
            GtkWidget *row = actionRow(jstr(p, "name"), current ? "Library, history and picks are this profile's." : "");
            adw_action_row_add_prefix(ADW_ACTION_ROW(row), avatar(jstr(p, "name"), jstr(p, "image"), 36));
            GtkWidget *edit = iconButton("document-edit-symbolic", "Edit profile", {"flat", "circular"});
            gtk_widget_set_valign(edit, GTK_ALIGN_CENTER);
            auto *keep = json_object_ref(p);
            g_object_set_data_full(G_OBJECT(edit), "profile", keep, +[](gpointer o) { json_object_unref(static_cast<JsonObject *>(o)); });
            onClick(edit, [keep] { profileDialog(keep); });
            adw_action_row_add_suffix(ADW_ACTION_ROW(row), edit);
            if (current) {
                adw_action_row_add_suffix(ADW_ACTION_ROW(row), checkMark());
            } else {
                gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), TRUE);
                on(row, "activated", [id] { st().call("profile", J{{"id", id}}); });
            }
            rows.push_back(row);
        }
        GtkWidget *create = actionRow("Create profile", "Each profile keeps its own history, favourites, tags and picks.");
        GtkWidget *plus = gtk_image_new_from_icon_name("list-add-symbolic");
        adw_action_row_add_prefix(ADW_ACTION_ROW(create), plus);
        gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(create), TRUE);
        on(create, "activated", [] { profileDialog(nullptr); });
        rows.push_back(create);
    });
}

void extensionsGroup(GtkWidget *page)
{
    GtkWidget *top = group(page, nullptr);
    propSwitch(top, "Auto-approve the DMS plugin", "autoApproveExtensions", true, "Enable the DMS Roon plugin's extension by itself when it shows up.");
    GtkWidget *auth = navRow("Authorizations", "", [] { pushSubpage(authorizationsPage()); });
    gtk_widget_set_name(auth, "ext-authorizations");
    st().watch(auth, "extensionAuthorizations", [auth] {
        const guint n = jlen(st().propArr("extensionAuthorizations"));
        setSubtitle(auth, n == 0 ? "No saved authorizations." : n == 1 ? "1 authorized extension" : std::to_string(n) + " authorized extensions");
    });
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(top), auth);

    GtkWidget *g = group(page, "Discovered Roon extensions");
    dynamicRows(g, {"extensions"}, [g](std::vector<GtkWidget *> &rows) {
        JsonArray *arr = st().propArr("extensions");
        for (guint i = 0; i < jlen(arr); ++i) {
            JsonObject *e = jat(arr, i);
            const std::string oid = jstr(e, "oid");
            // Roon's button: needsAuthorization -> Enable, else needsPairing -> Pair, else Disable.
            // userDisabled: the user turned it off, so Enable is what brings it back.
            const bool enable = jbool(e, "needsAuthorization") || jbool(e, "userDisabled");
            const bool pair = !enable && jbool(e, "needsPairing");
            std::vector<std::string> parts;
            if (!jstr(e, "publisher").empty())
                parts.push_back(jstr(e, "publisher"));
            if (!jstr(e, "version").empty())
                parts.push_back("Version " + jstr(e, "version"));
            std::string sub;
            for (const std::string &p : parts)
                sub += (sub.empty() ? "" : " \u00b7 ") + p;
            GtkWidget *row = actionRow(jstr(e, "name").empty() ? jstr(e, "extensionId") : jstr(e, "name"), sub);
            if (!jstr(e, "status").empty()) {
                GtkWidget *st2 = label(jstr(e, "status"), {jbool(e, "statusIsError") ? "error" : "dim-label", "caption"}, 1.0f);
                gtk_widget_set_valign(st2, GTK_ALIGN_CENTER);
                gtk_widget_set_name(st2, "ext-status");
                adw_action_row_add_suffix(ADW_ACTION_ROW(row), st2);
            }
            if (jbool(e, "supportsSettings")) {   // dialog_extension_settings
                GtkWidget *sb = rowButton("Settings", [oid] { extensionSettingsDialog(oid); }, {"flat"});
                gtk_widget_set_name(sb, "ext-settings");
                adw_action_row_add_suffix(ADW_ACTION_ROW(row), sb);
            }
            const char *text = enable ? "Enable" : pair ? "Pair" : "Disable";
            const char *method = enable ? "authorizeExtension" : pair ? "pairExtension" : "deauthorizeExtension";
            GtkWidget *b = rowButton(text, [oid, method] { st().call(method, J{{"oid", oid}}); },
                                     enable ? std::initializer_list<const char *>{"suggested-action"} : std::initializer_list<const char *>{});
            gtk_widget_set_name(b, "ext-button");
            adw_action_row_add_suffix(ADW_ACTION_ROW(row), b);
            rows.push_back(row);
        }
        // Roon shows the header only over a list; Loom says so when there is none.
        adw_preferences_group_set_title(ADW_PREFERENCES_GROUP(g), jlen(arr) ? "Discovered Roon extensions" : "");
        if (jlen(arr) == 0) {
            GtkWidget *none = actionRow("No extensions discovered", "Roon extensions running on your network appear here.");
            rows.push_back(none);
        }
    });
}

GtkWidget *profilesPage()
{
    return lazyPage("profiles", "Profiles", "system-users-symbolic", [](GtkWidget *page) { profilesGroup(page); });
}

GtkWidget *extensionsPage()
{
    return lazyPage("extensions", "Extensions", "application-x-addon-symbolic", [](GtkWidget *page) { extensionsGroup(page); });
}

// --- General --------------------------------------------------------------------------------
std::string albumDisplaySummary()
{
    std::vector<std::string> on;
    Store &s = st();
    if (s.pref("albumFormat", false))
        on.push_back("Format");
    if (s.pref("albumLoudness", false))
        on.push_back("Dynamic range");
    if (s.pref("albumPick", false))
        on.push_back("Pick");
    if (s.pref("albumRating", false))
        on.push_back("Rating");
    if (s.pref("albumCompilation", false))
        on.push_back("Compilation");
    if (s.pref("albumExplicit", true))
        on.push_back("Explicit");
    if (s.pref("albumTidal", true))
        on.push_back("TIDAL");
    if (s.pref("albumInLibrary", true))
        on.push_back("In library");
    std::string out;
    for (const std::string &p : on)
        out += (out.empty() ? "" : " \u00b7 ") + p;
    return out.empty() ? "None shown" : out;
}

std::string enabledSummary(const char *prop, const char *nameKey, const char *fallbackKey, size_t cap, const char *none)
{
    std::vector<std::string> on;
    JsonArray *arr = st().propArr(prop);
    for (guint i = 0; i < jlen(arr); ++i)
        if (jbool(jat(arr, i), "enabled"))
            on.push_back(jstr(jat(arr, i), nameKey).empty() ? jstr(jat(arr, i), fallbackKey) : jstr(jat(arr, i), nameKey));
    if (on.empty())
        return none;
    std::string out;
    for (size_t i = 0; i < on.size() && i < cap; ++i)
        out += (i ? " \u00b7 " : "") + on[i];
    if (on.size() > cap)
        out += " (+" + std::to_string(on.size() - cap) + ")";
    return out;
}

void browsingGroup(GtkWidget *page)
{
    GtkWidget *g = group(page, "Browsing preferences");
    propSwitch(g, "Always show the sidebar (when space permits)", "railStartsExpanded", true);
    propSwitch(g, "Show playlists in the sidebar", "playlistsInRail", true);
    GtkWidget *album = navRow("Customize album display", "", [] { pushSubpage(albumDisplayPage()); });
    st().watch(album, "prefs", [album] { setSubtitle(album, albumDisplaySummary()); });
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), album);
    prefSwitch(g, "Allow for more covers and photos", "allowMoreCovers", false, "Smaller grid cells, so more albums and artists fit on screen.");
    prefSwitch(g, "Show scroll-to-top button", "showScrollToTop", true, "A floating button to jump back to the top of long pages.");
    // Roon's help icon beside the switch: win_show_hidden_help
    GtkWidget *hidden = prefSwitch(g, "Show hidden tracks and albums", "showHidden", false);
    GtkWidget *help = gtk_menu_button_new();
    gtk_menu_button_set_icon_name(GTK_MENU_BUTTON(help), "help-about-symbolic");
    addClasses(help, {"flat", "circular"});
    gtk_widget_set_valign(help, GTK_ALIGN_CENTER);
    gtk_widget_set_tooltip_text(help, "Show hidden tracks and albums");
    gtk_widget_set_name(help, "setting-hidden-help");
    GtkWidget *hp = gtk_popover_new();
    GtkWidget *hb = vbox(sp::s);
    setMargins(hb, sp::m);
    gtk_box_append(GTK_BOX(hb), label("Show hidden tracks and albums", {"heading"}));
    GtkWidget *ht = label("Tracks and albums may be hidden manually or because they have been automatically flagged as duplicates. By default, Roon does not display "
                          "these items. Setting this option to \"Yes\" will cause hidden tracks and albums to be shown.");
    gtk_label_set_wrap(GTK_LABEL(ht), TRUE);
    gtk_label_set_max_width_chars(GTK_LABEL(ht), 40);
    gtk_box_append(GTK_BOX(hb), ht);
    gtk_popover_set_child(GTK_POPOVER(hp), hb);
    gtk_menu_button_set_popover(GTK_MENU_BUTTON(help), hp);
    adw_action_row_add_suffix(ADW_ACTION_ROW(hidden), help);
    prefSwitch(g, "Folder browser shows cover art when available", "folderArt", true, "Folders with an album cover show it instead of the folder icon.");
    comboRow(g, "Show composer credits", "Which credit lines tracks show.", {{"Less", "less"}, {"Default", "default"}, {"More", "more"}, {"Always", "always"}},
             [] { return st().propStr("composerCredits").empty() ? std::string("default") : st().propStr("composerCredits"); },
             [](const std::string &v) { st().setSetting("composerCredits", Jv(v)); }, {"composerCredits"});
    GtkWidget *lang = navRow("Languages for artist and album names", "", [] { pushSubpage(languagesPage()); });
    st().watch(lang, "nameLanguages", [lang] { setSubtitle(lang, enabledSummary("nameLanguages", "native", "tag", 4, "English")); });
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), lang);
    GtkWidget *ed = navRow("Editorial sources", "", [] { pushSubpage(editorialPage()); });
    st().watch(ed, "editorialList", [ed] { setSubtitle(ed, enabledSummary("editorialList", "name", "source", 3, "None")); });
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), ed);
}

void albumPageGroup(GtkWidget *page)
{
    GtkWidget *g = group(page, "Album page");
    propSwitch(g, "Show track numbers", "showTrackNumbers", false, "Before each track title.");
    propSwitch(g, "Show playlist links", "showPlaylistLinks", false, "Under each track: the playlists it is in.");
    propSwitch(g, "Show track tag links", "showTagLinks", false, "Under each track: its tags.");
    prefSwitch(g, "Show library counts for recordings", "libraryCounts", false, "On album tracks: count only the recordings in your library, not streaming ones.");
}

// Local setting (state.ini): the Essentials strip on artist pages.
void artistPageGroup(GtkWidget *page)
{
    GtkWidget *g = group(page, "Artist page");
    GtkWidget *row = adw_switch_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), "Show Essentials on artist pages");
    adw_action_row_set_subtitle(ADW_ACTION_ROW(row), "Shows a strip on artist pages, with quick access to the artist's Essentials.");
    adw_switch_row_set_active(ADW_SWITCH_ROW(row), stateBool("artist", "essentials", true));
    gtk_widget_set_name(row, "setting-essentials");
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), row);
    on(row, "notify::active", [row] {
        stateSetBool("artist", "essentials", adw_switch_row_get_active(ADW_SWITCH_ROW(row)));
    });

    // The Core remembers which artists you hid Essentials for: say how many and bring them all back.
    GtkWidget *all = actionRow("Show Essentials for all artists", "");
    gtk_widget_set_name(all, "setting-essentials-all");
    GtkWidget *btn = rowButton("Show for all", [] { st().call("essentialsShowAll"); });
    adw_action_row_add_suffix(ADW_ACTION_ROW(all), btn);
    st().watch(all, "artistExtras", [all, btn] {
        JsonObject *x = st().propObj("artistExtras");
        const gint64 n = jint(x, "essentialsHiddenCount", -1);
        setSubtitle(all, n < 0 ? "Brings back the Essentials you hid on artist pages." : n == 0 ? "You haven't hidden Essentials for any artist." : n == 1 ? "1 artist has Essentials hidden." : std::to_string(n) + " artists have Essentials hidden.");
        gtk_widget_set_sensitive(btn, n != 0);
    });
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), all);
    st().call("essentialsHiddenCount");
}

void sortGroup(GtkWidget *page)
{
    GtkWidget *g = group(page, "Sort");
    auto pref = [g](const char *title, const char *key, std::vector<Choice> choices, const char *def) {
        const std::string k = key, d = def;
        comboRow(g, title, nullptr, choices, [k, d] { return st().prefStr(k.c_str(), d); },
                 [k](const std::string &v) { st().setSetting("prefs." + k, Jv(v)); }, {"prefs"});
    };
    pref("Album dates for sorting", "albumDates", {{"Original release date", "original"}, {"Release date", "release"}}, "original");
    pref("Name for artist sorting", "artistSort", {{"First name", "first"}, {"Last name", "last"}}, "first");
    pref("Name for composer sorting", "composerSort", {{"First name", "first"}, {"Last name", "last"}}, "last");
    pref("Name for compilation sorting", "compilationSort", {{"Use album title", "title"}, {"Use \"Various Artists\"", "various"}}, "title");
}

// A combo over listenLaterPrefs.<key> with fixed stops; a value between two stops shows the nearest.
// dialog_listen_later_preferences: a slider with five stops per threshold ("Never" first); a drag end or a click on a stop saves.
void thresholdRow(GtkWidget *g, const char *title, const char *key, const std::vector<std::pair<std::string, double>> &stops, double def)
{
    GtkWidget *row = adw_preferences_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), title);
    gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), FALSE);
    GtkWidget *box = vbox(sp::s);
    setMargins(box, sp::m, sp::m, sp::s, sp::m);
    gtk_box_append(GTK_BOX(box), label(title));
    GtkWidget *scale = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 0, double(stops.size() - 1), 1);
    gtk_scale_set_draw_value(GTK_SCALE(scale), FALSE);
    gtk_range_set_round_digits(GTK_RANGE(scale), 0);
    for (size_t i = 0; i < stops.size(); ++i)
        gtk_scale_add_mark(GTK_SCALE(scale), double(i), GTK_POS_BOTTOM, stops[i].first.c_str());
    gtk_widget_set_name(scale, (std::string("listenlater-") + key).c_str());
    gtk_box_append(GTK_BOX(box), scale);
    adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
    gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row), box);
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), row);
    const std::string k = key;
    auto *syncing = new bool(false);
    g_object_set_data_full(G_OBJECT(scale), "syncing", syncing, +[](gpointer d) { delete static_cast<bool *>(d); });
    auto send = [k, stops, scale, syncing] {
        if (*syncing)
            return;
        const size_t i = size_t(std::lround(gtk_range_get_value(GTK_RANGE(scale))));
        if (i >= stops.size())
            return;
        if (k == "duration")
            st().call("listenLaterThreshold", J{{"key", k.c_str()}, {"value", int(std::lround(stops[i].second))}});
        else
            st().call("listenLaterThreshold", J{{"key", k.c_str()}, {"value", stops[i].second}});
    };
    on(scale, "value-changed", [scale, syncing] {
        if (*syncing)
            return;
        const double v = std::round(gtk_range_get_value(GTK_RANGE(scale)));   // the stops only
        if (v != gtk_range_get_value(GTK_RANGE(scale))) {
            *syncing = true;
            gtk_range_set_value(GTK_RANGE(scale), v);
            *syncing = false;
        }
    });
    GtkGesture *release = gtk_gesture_click_new();
    gtk_event_controller_set_propagation_phase(GTK_EVENT_CONTROLLER(release), GTK_PHASE_CAPTURE);
    on(release, "released", send);
    gtk_widget_add_controller(scale, GTK_EVENT_CONTROLLER(release));
    setStepAction(scale, [scale, send](const std::string &v) {   // act:listenlater-duration=<stop index>
        gtk_range_set_value(GTK_RANGE(scale), std::atof(v.c_str()));
        send();
    });
    st().watch(row, "listenLaterPrefs", [row, scale, k, stops, def, syncing] {
        JsonObject *p = st().propObj("listenLaterPrefs");
        const bool loaded = jbool(p, "loaded");
        gtk_widget_set_sensitive(row, loaded);
        const double cur = jhas(p, k.c_str()) ? jnum(p, k.c_str()) : def;
        size_t best = 0;
        for (size_t i = 1; i < stops.size(); ++i)
            if (std::fabs(stops[i].second - cur) < std::fabs(stops[best].second - cur))
                best = i;
        *syncing = true;
        gtk_range_set_value(GTK_RANGE(scale), double(best));
        *syncing = false;
    });
}

// The switch is the Core's, for everybody; a Core without Continue Listening has no group.
void continueListeningGroup(GtkWidget *page)
{
    GtkWidget *g = group(page, "Continue Listening");
    gtk_widget_set_name(g, "general-continue-listening");
    GtkWidget *row = switchRow(g, "Show Continue Listening on Home", "For every profile on this Roon Server, in Roon and Roon ARC.",
              [] { return jbool(st().propObj("continueListening"), "enabled"); },
              [](bool on) { st().call("continueListeningSet", J{{"on", on}}); }, {"continueListening"});
    gtk_widget_set_name(row, "setting-continue-listening");
    st().watch(g, "continueListening", [g] { gtk_widget_set_visible(g, jbool(st().propObj("continueListening"), "supported")); });
}

void listenLaterGroup(GtkWidget *page)
{
    GtkWidget *g = group(page, "Listen Later", "Move content to the Played section after either:");
    propSwitch(g, "Show Listen Later on Home", "listenLaterOnHome", false, "A Listen Later card after Recent activity.");
    if (!st().feature("coreAdmin")) {
        adw_preferences_group_set_description(ADW_PREFERENCES_GROUP(g), nullptr);
        return;
    }
    thresholdRow(g, "Duration played", "duration", {{"Never", 0}, {"15 min", 900}, {"30 min", 1800}, {"1 hr", 3600}, {"2 hrs", 7200}}, 1800);
    thresholdRow(g, "Percentage played (albums and tracks only)", "percent", {{"Never", 0}, {"25%", 0.25}, {"50%", 0.5}, {"75%", 0.75}, {"100%", 1.0}}, 0.25);
}

void streamingGroup(GtkWidget *page)
{
    GtkWidget *g = group(page, "Streaming content preferences");
    // "Streaming service preference": shown with the Core's V2 support and a signed-in service
    GtkWidget *pref = adw_combo_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(pref), "Streaming service preference");
    gtk_widget_set_name(pref, "setting-streaming-service");
    auto prefValues = std::make_shared<std::vector<std::string>>();
    auto prefQuiet = std::make_shared<bool>(false);
    st().watch(pref, "serverSettings", [pref, prefValues, prefQuiet] {
        JsonObject *s2 = jobj(st().propObj("serverSettings"), "streaming");
        gtk_widget_set_visible(pref, jbool(s2, "supported"));
        GtkStringList *sl = gtk_string_list_new(nullptr);
        prefValues->clear();
        guint sel = GTK_INVALID_LIST_POSITION;
        for (guint i = 0; i < jlen(jarr(s2, "options")); ++i) {
            JsonObject *o = jat(jarr(s2, "options"), i);
            gtk_string_list_append(sl, jstr(o, "label").c_str());
            prefValues->push_back(jstr(o, "value"));
            if (prefValues->back() == jstr(s2, "value"))
                sel = i;
        }
        *prefQuiet = true;
        adw_combo_row_set_model(ADW_COMBO_ROW(pref), G_LIST_MODEL(sl));
        adw_combo_row_set_selected(ADW_COMBO_ROW(pref), sel);
        *prefQuiet = false;
        g_object_unref(sl);
    });
    on(pref, "notify::selected", [pref, prefValues, prefQuiet] {
        const guint i = adw_combo_row_get_selected(ADW_COMBO_ROW(pref));
        if (!*prefQuiet && i < prefValues->size())
            st().call("corePreferredStreamingService", J{{"value", (*prefValues)[i]}});
    });
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), pref);
    GtkWidget *edited = switchRow(g, "Prefer edited versions (\"Clean\")", "This does not block access to explicit content.",
                                  [] { return jbool(st().propObj("corePrefs"), "preferEdited"); },
                                  [](bool on) { st().call("corePref", J{{"key", "preferEdited"}, {"value", on}}); }, {"corePrefs"});
    GtkWidget *mqa = group(page, "MQA", "How would you like Roon to treat MQA encoded content?");
    static const struct {
        const char *value, *text;
    } opts[] = {{"Prefer", "Prefer MQA over anything else"},
                {"Default", "Treat MQA as better than CD quality, but not as good as lossless hi-res content"},
                {"Avoid", "Treat MQA as worse than CD quality, but not as bad as lossy codecs"},
                {"ReallyAvoid", "Prefer anything else over MQA"}};
    std::vector<GtkWidget *> rows, marks;
    for (const auto &o : opts) {
        GtkWidget *row = actionRow(o.text);
        adw_action_row_set_title_lines(ADW_ACTION_ROW(row), 0);
        GtkWidget *mark = checkMark();
        adw_action_row_add_suffix(ADW_ACTION_ROW(row), mark);
        gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), TRUE);
        const std::string value = o.value;
        on(row, "activated", [value] {
            JsonObject *c = st().propObj("corePrefs");
            if (jbool(c, "loaded") && jstr(c, "mqa") != value)
                st().call("corePref", J{{"key", "mqa"}, {"value", value}});
        });
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(mqa), row);
        rows.push_back(row);
        marks.push_back(mark);
    }
    st().watch(g, "corePrefs", [g, edited, mqa, rows, marks] {
        JsonObject *c = st().propObj("corePrefs");
        const bool loaded = jbool(c, "loaded"), supported = jbool(c, "supported");
        const bool show = !loaded || supported;
        gtk_widget_set_visible(g, show);
        gtk_widget_set_visible(mqa, show);
        std::string desc = "Choose what content your Roon Server prioritizes for radio, artist discographies, search results, and other recommendation features in Roon. "
                           "When available, Roon will always feature the highest quality content from your library.";
        if (!loaded)
            desc += " These settings live on the Core, so they show once Loom is connected.";
        adw_preferences_group_set_description(ADW_PREFERENCES_GROUP(g), desc.c_str());
        gtk_widget_set_sensitive(edited, loaded);
        for (size_t i = 0; i < rows.size(); ++i) {
            gtk_widget_set_sensitive(rows[i], loaded);
            gtk_widget_set_visible(marks[i], loaded && jstr(c, "mqa") == opts[i].value);
        }
    });
}

void desktopGroup(GtkWidget *page);

GtkWidget *generalPage()
{
    return lazyPage("general", "General", "preferences-system-symbolic", [](GtkWidget *page) {
        if (st().feature("coreAdmin"))
            coreGroup(page);
        browsingGroup(page);
        albumPageGroup(page);
        if (st().feature("essentials"))
            artistPageGroup(page);
        sortGroup(page);
        if (!st().arcMode())
            continueListeningGroup(page);
        listenLaterGroup(page);
        if (st().feature("coreAdmin"))
            streamingGroup(page);
        if (st().arcMode()) {   // what Loom has under Setup and Audio
            sui::clientGroup(page);
            desktopGroup(page);
        }
    });
}

} // namespace

// --- Setup: Roon's client prefs for this device (settings_setup_pane) ----------------------------
void sui::clientGroup(GtkWidget *page)
{
    GtkWidget *g = group(page, "This device", "These only change this window, not the Core or your other devices.");

    // Theme: Roon's two themes; GTK switches at once, so there is nothing to restart.
    comboRow(g, "Theme", nullptr, {{"Light", "light"}, {"Dark", "dark"}},
             [] {
                 const std::string t = clientTheme();
                 return t.empty() ? std::string(adw_style_manager_get_dark(adw_style_manager_get_default()) ? "dark" : "light") : t;
             },
             [](const std::string &v) {
                 g_key_file_set_string(app().state, "client", "theme", v.c_str());
                 app().saveState();
                 applyClientPrefs();
             }, {});

    // Text size: Roon's "Default", "Large", "Very Large" (user_font_scale_preference).
    comboRow(g, "Text size", nullptr, {{"Default", "default"}, {"Large", "large"}, {"Very Large", "verylarge"}},
             [] { return std::string(clientTextSize() == 2 ? "large" : clientTextSize() == 3 ? "verylarge" : "default"); },
             [](const std::string &v) {
                 g_key_file_set_integer(app().state, "client", "textSize", v == "large" ? 2 : v == "verylarge" ? 3 : 1);
                 app().saveState();
                 applyClientPrefs();
             }, {});

    GtkWidget *ptr = adw_switch_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(ptr), "Hide mouse pointer");
    adw_action_row_set_subtitle(ADW_ACTION_ROW(ptr), "Be careful, you won't be able to see the mouse pointer after turning this on. This feature is meant for touchscreens.");
    gtk_widget_set_name(ptr, "setting-hide-pointer");
    adw_switch_row_set_active(ADW_SWITCH_ROW(ptr), stateBool("client", "hidePointer", false));
    on(ptr, "notify::active", [ptr] {
        const bool on = adw_switch_row_get_active(ADW_SWITCH_ROW(ptr));
        if (on == stateBool("client", "hidePointer", false))
            return;
        if (!on) {
            stateSetBool("client", "hidePointer", false);
            applyClientPrefs();
            return;
        }
        // Roon asks before the pointer goes away
        AdwDialog *d = adw_alert_dialog_new("Do you want to hide the mouse cursor?", "This will hide the mouse cursor when using Loom. This is only recommended for touch screen devices.");
        adw_alert_dialog_add_responses(ADW_ALERT_DIALOG(d), "cancel", "Cancel", "ok", "OK", nullptr);
        adw_alert_dialog_set_close_response(ADW_ALERT_DIALOG(d), "cancel");
        g_signal_connect(d, "response", cb(+[](AdwAlertDialog *, const char *resp, gpointer row) {
            const bool yes = g_strcmp0(resp, "ok") == 0;
            stateSetBool("client", "hidePointer", yes);
            applyClientPrefs();
            if (!yes)
                adw_switch_row_set_active(ADW_SWITCH_ROW(row), FALSE);
        }), ptr);
        presentOver(d);
    });
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), ptr);

    GtkWidget *tips = adw_switch_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(tips), "Show hover tooltips");
    adw_action_row_set_subtitle(ADW_ACTION_ROW(tips), "Hover your mouse over a control to see its label and keyboard shortcut.");
    gtk_widget_set_name(tips, "setting-tooltips");
    adw_switch_row_set_active(ADW_SWITCH_ROW(tips), stateBool("client", "tooltips", true));
    on(tips, "notify::active", [tips] {
        stateSetBool("client", "tooltips", adw_switch_row_get_active(ADW_SWITCH_ROW(tips)));
        applyClientPrefs();
    });
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), tips);

    prefSwitch(g, "Enable Roon Radio notifications", "radioNotifications", true,
               "30 seconds before the next track starts, Roon Radio will let you know what's coming up.");

    GtkWidget *cache = actionRow("Clear image cache", "Erases Loom's cache on this device. This requires a restart to take effect.");
    gtk_widget_set_name(cache, "setting-clear-image-cache");
    GtkWidget *clearBtn = rowButton("Clear", [] {
        // Roon's "Clear local cache" prompt. Loom empties its pictures at once either way; Restart now also relaunches.
        AdwDialog *d = adw_alert_dialog_new("Clear local cache", "Loom must restart in order to clear the local cache.");
        adw_alert_dialog_add_responses(ADW_ALERT_DIALOG(d), "later", "Restart later", "now", "Restart now", nullptr);
        adw_alert_dialog_set_response_appearance(ADW_ALERT_DIALOG(d), "now", ADW_RESPONSE_SUGGESTED);
        adw_alert_dialog_set_default_response(ADW_ALERT_DIALOG(d), "now");
        adw_alert_dialog_set_close_response(ADW_ALERT_DIALOG(d), "later");
        g_signal_connect(d, "response", cb(+[](AdwAlertDialog *, const char *resp, gpointer) {
            app().art.clearCache();
            if (g_strcmp0(resp, "now") == 0)
                app().restart();
            else
                app().toast("Cleared the image cache.");
        }), nullptr);
        presentOver(d);
    });
    gtk_widget_set_name(clearBtn, "clear-image-cache-btn");
    adw_action_row_add_suffix(ADW_ACTION_ROW(cache), clearBtn);
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), cache);
}

namespace {
// --- Audio ----------------------------------------------------------------------------------
void desktopGroup(GtkWidget *page)
{
    GtkWidget *g = group(page, "Desktop integration");
    GtkWidget *m = switchRow(g, "MPRIS media controls", nullptr, [] { return jbool(st().propObj("mprisStatus"), "enabled", true); },
                             [](bool on) { st().call("setMprisEnabled", J{{"enabled", on}}); }, {"mprisStatus"});
    st().watch(m, "mprisStatus", [m] {
        JsonObject *o = st().propObj("mprisStatus");
        const std::string svc = jstr(o, "serviceName").empty() ? (st().arcMode() ? "org.mpris.MediaPlayer2.Arc" : "org.mpris.MediaPlayer2.loom") : jstr(o, "serviceName");
        setSubtitle(m, jbool(o, "autoDisabled") ? "Auto-disabled because the DMS Roon extension (org.mpris.MediaPlayer2.roon) is active."
                       : jbool(o, "active")     ? "Active on D-Bus (" + svc + ")."
                                                : "Expose playback controls and metadata to desktop media applets and lock screens.");
    });
}

void raatGroup(GtkWidget *page)
{
    GtkWidget *g = group(page, "Built-in audio output (RAAT)");
    GtkWidget *sw = switchRow(g, "Native RAAT endpoint", nullptr, [] { return jbool(st().propObj("raatEndpoint"), "enabled"); },
                              [](bool on) { st().call("setRaatEndpoint", J{{"enabled", on}}); }, {"raatEndpoint"});
    st().watch(sw, "raatEndpoint", [sw] {
        JsonObject *o = st().propObj("raatEndpoint");
        gtk_widget_set_sensitive(sw, jbool(o, "compiled"));
        std::string sub;
        if (!jbool(o, "compiled"))
            sub = "Built without libraat-endpoint.so support.";
        else if (!jstr(o, "error").empty())
            sub = jstr(o, "error");
        else if (jbool(o, "running"))
            sub = "Running as \"" + (jstr(o, "effectiveName").empty() ? std::string("Loom") : jstr(o, "effectiveName")) + "\" on port " +
                  std::to_string(jint(o, "managerPort", 0)) + (jstr(o, "raatflectorServer").empty() ? "" : " \u00b7 RAATflector active");
        else
            sub = "Expose this device as a Roon Ready audio output using libraat-endpoint.so.";
        setSubtitle(sw, sub);
    });
    // The rest only exists when the endpoint was compiled in.
    GtkWidget *backend = comboRow(g, "Audio backend", nullptr, {{"PipeWire", "pipewire"}, {"ALSA", "alsa"}},
                                  [] { return jstr(st().propObj("raatEndpoint"), "backend").empty() ? std::string("pipewire") : jstr(st().propObj("raatEndpoint"), "backend"); },
                                  [](const std::string &v) { st().call("setRaatEndpoint", J{{"backend", v}}); }, {"raatEndpoint"});
    st().watch(backend, "raatEndpoint", [backend] {
        JsonObject *o = st().propObj("raatEndpoint");
        gtk_widget_set_visible(backend, jbool(o, "compiled"));
        setSubtitle(backend, jstr(o, "backend") == "alsa" ? "Direct ALSA hw: (bit-perfect PCM / DSD)."
                                                          : "PipeWire user-process mode (follows the desktop default output and sinks).");
    });
    GtkWidget *name = actionRow("Endpoint name");
    adw_action_row_add_suffix(ADW_ACTION_ROW(name), rowButton("Rename", [] {
        PromptOptions o;
        o.heading = "RAAT endpoint name";
        o.body = "How this device appears under Roon's Settings, Audio. Leave it blank to use the default name.";
        o.initial = jstr(st().propObj("raatEndpoint"), "name");
        o.allowEmpty = true;
        o.onConfirm = [](const std::string &n) { st().call("setRaatEndpoint", J{{"name", n}}); };
        prompt(o);
    }));
    st().watch(name, "raatEndpoint", [name] {
        JsonObject *o = st().propObj("raatEndpoint");
        gtk_widget_set_visible(name, jbool(o, "compiled"));
        setSubtitle(name, jstr(o, "effectiveName").empty() ? "Loom" : jstr(o, "effectiveName"));
    });
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), name);
    GtkWidget *flector = actionRow("RAATflector (Tailscale / VPN)");
    adw_action_row_add_suffix(ADW_ACTION_ROW(flector), rowButton("Configure", [] { raatflectorDialog(); }));
    st().watch(flector, "raatEndpoint", [flector] {
        JsonObject *o = st().propObj("raatEndpoint");
        gtk_widget_set_visible(flector, jbool(o, "compiled") && jbool(o, "hasRaatflector"));
        const std::string s = jstr(o, "raatflectorServer");
        setSubtitle(flector, s.empty() ? "Disabled (LAN multicast only). Set a RAATflector server for playback over Tailscale."
                                       : s + (jstr(o, "raatflectorToken").empty() ? "" : " (token set)"));
    });
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), flector);
}

GtkWidget *audioPage()
{
    return lazyPage("audio", "Audio", "audio-speakers-symbolic", [](GtkWidget *page) {
        desktopGroup(page);
        raatGroup(page);
        buildAudioDevicesPage(page);   // pages/settings_audio.cpp
    });
}

GtkWidget *displaysPage()
{
    return lazyPage("displays", "Displays", "tv-symbolic", [](GtkWidget *page) { buildDisplaysPage(page, true); });
}
} // namespace

GtkWidget *sui::settingsTab(const std::string &id)
{
    if (id == "profiles")
        return profilesPage();
    if (id == "extensions")
        return extensionsPage();
    if (id == "audio")
        return audioPage();
    if (id == "displays")
        return displaysPage();
    return generalPage();
}

int clientTextSize()
{
    GError *err = nullptr;
    const int v = g_key_file_get_integer(app().state, "client", "textSize", &err);
    if (err) {
        g_error_free(err);
        return 1;
    }
    return std::clamp(v, 0, 3);
}

std::string clientTheme()
{
    gchar *t = g_key_file_get_string(app().state, "client", "theme", nullptr);
    std::string out = t ? t : "";
    g_free(t);
    return out;
}

// The saved client prefs: the mouse pointer over the window, the text size (GtkSettings gtk-xft-dpi, scaled from what
// the desktop set), the theme (only once one was picked; a test run keeps the one it asked for) and the hover tooltips
// (hidden, not removed: screen readers still have the labels). Run at startup and when a setting changes.
void applyClientPrefs()
{
    if (!app().win)
        return;
    gtk_widget_set_cursor_from_name(GTK_WIDGET(app().win), stateBool("client", "hidePointer", false) ? "none" : nullptr);
    static const double scale[] = {0.9, 1.0, 1.15, 1.3};
    GtkSettings *gs = gtk_settings_get_default();
    static int baseDpi = 0;
    if (baseDpi == 0) {
        int dpi = 0;
        g_object_get(gs, "gtk-xft-dpi", &dpi, nullptr);
        baseDpi = dpi > 0 ? dpi : 96 * 1024;
    }
    const int want = int(baseDpi * scale[clientTextSize()]);
    int cur = 0;
    g_object_get(gs, "gtk-xft-dpi", &cur, nullptr);
    if (cur != want)
        g_object_set(gs, "gtk-xft-dpi", want, nullptr);
    const std::string theme = clientTheme();
    if (!theme.empty() && app().shot.out.empty())
        adw_style_manager_set_color_scheme(adw_style_manager_get_default(), theme == "dark" ? ADW_COLOR_SCHEME_FORCE_DARK : ADW_COLOR_SCHEME_FORCE_LIGHT);
    static GtkCssProvider *noTips = nullptr;
    const bool tips = stateBool("client", "tooltips", true);
    if (!tips && !noTips) {
        noTips = gtk_css_provider_new();
        gtk_css_provider_load_from_string(noTips, "tooltip { opacity: 0; }");
        gtk_style_context_add_provider_for_display(gdk_display_get_default(), GTK_STYLE_PROVIDER(noTips), GTK_STYLE_PROVIDER_PRIORITY_USER);
    } else if (tips && noTips) {
        gtk_style_context_remove_provider_for_display(gdk_display_get_default(), GTK_STYLE_PROVIDER(noTips));
        g_clear_object(&noTips);
    }
}

} // namespace loom::gtk