#include "arc.h"

#include "app.h"
#include "muse.h"
#include "pages/settings.h"
#include "spacing.h"
#include "widgets.h"

#include <adwaita.h>

#include <algorithm>
#include <cmath>
#include <set>

namespace loom::gtk::arc {

namespace {
Store &S() { return app().store; }

std::string joined(std::initializer_list<std::string> parts, const char *sep = " · ")
{
    std::string out;
    for (const std::string &p : parts)
        if (!p.empty())
            out += (out.empty() ? "" : sep) + p;
    return out;
}

void say(const std::string &text)
{
    if (!text.empty())
        app().toast(text);
}

GtkWidget *wrapped(const std::string &text, std::initializer_list<const char *> classes = {})
{
    GtkWidget *l = label(text, classes, 0.5f);
    gtk_label_set_wrap(GTK_LABEL(l), TRUE);
    gtk_label_set_justify(GTK_LABEL(l), GTK_JUSTIFY_CENTER);
    return l;
}

GtkWidget *pill(const char *text, bool suggested, std::function<void()> fn)
{
    GtkWidget *b = gtk_button_new_with_label(text);
    gtk_widget_add_css_class(b, "pill");
    if (suggested)
        gtk_widget_add_css_class(b, "suggested-action");
    gtk_widget_set_halign(b, GTK_ALIGN_CENTER);
    onClick(b, std::move(fn));
    return b;
}
} // namespace

bool active() { return S().arcMode(); }
JsonObject *obj(const char *name) { return S().propObj((std::string("arc:") + name).c_str()); }
JsonObject *muse(const char *block)
{
    JsonObject *s = jobj(obj("muse"), "settings");
    return block ? jobj(s, block) : s;
}
bool museOn()
{
    return std::any_of(std::begin(arcwords::kBlocks), std::end(arcwords::kBlocks), [](const auto &b) { return b.switchable && jbool(muse(b.key), "is_enabled"); });
}

void request(const char *method, const J &args, LoomIpcClient::ReplyCallback done) { S().request(std::string("arc:") + method, args, std::move(done)); }
void call(const char *method, const J &args)
{
    request(method, args, [](bool ok, JsonNode *v) {
        if (!ok)
            say(jstr(v));
    });
}
void requestFor(gpointer owner, const char *method, const J &args, LoomIpcClient::ReplyCallback done)
{
    auto ref = std::shared_ptr<GWeakRef>(new GWeakRef, [](GWeakRef *r) {
        g_weak_ref_clear(r);
        delete r;
    });
    g_weak_ref_init(ref.get(), owner);
    request(method, args, [ref, done](bool ok, JsonNode *v) {
        if (gpointer o = g_weak_ref_get(ref.get())) {
            done(ok, v);
            g_object_unref(o);
        }
    });
}

// ============================================================================================
// downloads
// ============================================================================================
JsonObject *downloadOf(const std::string &type, const std::string &id)
{
    Model *m = S().model("arc:downloads");
    for (int i = 0; i < m->count(); ++i)
        if (JsonObject *r = m->row(i); r && jstr(r, "objectId") == id && jstr(r, "objectType") == type)
            return r;
    return nullptr;
}

namespace {
void askCellular(const std::string &type, const std::string &id, double bytes)
{
    const std::string what = type == "playlist" ? "playlist" : "album";
    sui::confirm("Download over a metered connection?",
                 "This " + what + (bytes > 0 ? " uses about " + arcwords::bytes(bytes) + " of your data." : " counts against your data."), "Download anyway", false,
                 [type, id] { download(type, id, true); });
}
} // namespace

void download(const std::string &type, const std::string &id, bool force)
{
    request("download", J{{"objectType", type}, {"objectId", id}, {"force", force}}, [type, id](bool ok, JsonNode *v) {
        if (!ok)
            say(jstr(v));
        else if (!jstr(jobj(v), "needsConfirmation").empty())
            askCellular(type, id, jnum(jobj(v), "estimatedBytes"));
        else
            say("Added to your downloads.");
    });
}

void removeDownload(const std::string &type, const std::string &id)
{
    request("removeDownload", J{{"objectType", type}, {"objectId", id}}, [](bool ok, JsonNode *v) { say(ok ? "Removed from your downloads." : jstr(v)); });
}

std::string statusText(JsonObject *r)
{
    const std::string s = jstr(r, "status");
    if (s == "inProgress")
        return std::to_string(std::lround(jnum(r, "progress") * 100)) + " %";
    if (s == "queued")
        return "Queued";
    if (s == "paused")
        return "Paused";
    if (s == "waitingToConvert")
        return "Converting to " + arcwords::text(arcwords::kQuality, jstr(r, "quality"));
    if (s == "failed")
        return jstr(r, "error").empty() ? "Failed" : jstr(r, "error");
    return {};
}

// Starts the download, shows how far it is, and takes a finished one off again.
GtkWidget *downloadButton(const std::string &type, const std::string &id, bool downloadable)
{
    GtkWidget *b = iconButton("document-save-symbolic", "Download", {"circular"});
    gtk_widget_set_name(b, "arc-download");
    onClick(b, [type, id] {
        const std::string s = jstr(downloadOf(type, id), "status");
        if (s.empty() || s == "failed")
            download(type, id);
        else
            removeDownload(type, id);
    });
    S().watch(b, "arc:downloads", [b, type, id, downloadable] {
        JsonObject *r = id.empty() ? nullptr : downloadOf(type, id);
        const std::string s = jstr(r, "status");
        gtk_widget_set_visible(b, r || downloadable);
        const std::string percent = std::to_string(std::lround(jnum(r, "progress") * 100));
        if (s == "inProgress")
            gtk_button_set_child(GTK_BUTTON(b), label(percent + "%", {"caption", "numeric"}, 0.5f));
        else
            gtk_button_set_icon_name(GTK_BUTTON(b), s.empty() ? "document-save-symbolic" : s == "completed" ? "object-select-symbolic"
                                                                                    : s == "failed" ? "dialog-warning-symbolic" : "content-loading-symbolic");
        if (s == "completed")
            gtk_widget_add_css_class(b, "suggested-action");
        else
            gtk_widget_remove_css_class(b, "suggested-action");
        gtk_widget_set_tooltip_text(b, s.empty() ? "Download" : s == "completed" ? "Remove from downloads" : s == "failed" ? "Download failed, try again"
                                       : ((s == "inProgress" ? "Downloading, " + percent + " %" : std::string("Waiting to download")) + ". Click to cancel").c_str());
    });
    return b;
}

// ============================================================================================
// sign-in
// ============================================================================================
namespace {

struct SignIn {
    GtkWidget *root = nullptr, *shell = nullptr, *holder = nullptr;
    GtkWidget *bar = nullptr, *barText = nullptr;    // the keys' download
    std::string shot, drawn;
    bool late = false;                               // arcd starts in a moment: no message about it before 4 s are over
    bool askProfile = false;                         // a server was picked here: who listens is asked once
} g_in;

std::string step()
{
    if (!g_in.shot.empty())
        return g_in.shot;
    if (!S().propStr("wrongDaemon").empty())
        return "wrong";
    JsonObject *se = obj("session");
    if (!S().connected() || jstr(se, "state").empty())
        return g_in.late ? "daemon" : "";
    if (jstr(se, "state") != "loggedIn")
        return "login";
    if (S().propStr("coreId").empty()) {   // the props come one by one at start: no question while the saved server is on its way
        const std::string c = jstr(obj("connection"), "state");
        return c == "idle" || c == "unreachable" || c == "error" ? "core" : "";
    }
    return g_in.askProfile && jlen(S().propArr("profiles")) > 1 ? "profile" : "";
}

void login()
{
    request("login", J(), [](bool ok, JsonNode *v) {
        if (!ok)
            say(jstr(v));
        else if (!jstr(jobj(v), "url").empty() && !jbool(jobj(v), "opensBrowser"))
            app().openUri(jstr(jobj(v), "url"));
    });
}

void chooseKeysFile()
{
    GtkFileDialog *d = gtk_file_dialog_new();
    gtk_file_dialog_set_title(d, "Choose the app constants file");
    gtk_file_dialog_open(d, GTK_WINDOW(app().win), nullptr, +[](GObject *o, GAsyncResult *r, gpointer) {
        if (GFile *f = gtk_file_dialog_open_finish(GTK_FILE_DIALOG(o), r, nullptr)) {
            if (gchar *p = g_file_get_path(f)) {
                call("importConstants", J{{"path", p}});
                g_free(p);
            }
            g_object_unref(f);
        }
    }, nullptr);
    g_object_unref(d);
}

void updateKeysBar()
{
    if (!g_in.bar)
        return;
    JsonObject *k = obj("constants");
    const double got = jnum(k, "received"), total = jnum(k, "total");
    gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(g_in.bar), total > 0 ? std::clamp(got / total, 0.0, 1.0) : 0);
    char b[96] = "Downloading the Roon ARC app's keys";
    if (total > 0)
        g_snprintf(b, sizeof b, "Downloading the Roon ARC app's keys: %.1f of %.1f MB", got / 1e6, total / 1e6);
    gtk_label_set_text(GTK_LABEL(g_in.barText), b);
}

void fillLogin(AdwStatusPage *page, GtkWidget *box)
{
    JsonObject *se = obj("session"), *k = obj("constants");
    const std::string state = jstr(se, "state"), keys = jstr(k, "state"), url = S().propStr("arc:loginUrl");
    const bool canLogin = jbool(se, "canLogin");
    adw_status_page_set_icon_name(page, "audio-headphones-symbolic");
    adw_status_page_set_title(page, "Sign in to your Roon account");
    auto add = [box](GtkWidget *w) { gtk_box_append(GTK_BOX(box), w); };
    if (!canLogin) {
        if (jstr(k, "source") == "config") {   // a file named in arcd.conf: only the config can fix it
            std::string why = jstr(k, "error").empty() ? jstr(se, "constantsError") : jstr(k, "error");
            add(wrapped("arcd can't sign in: " + (why.empty() ? "the constants file in arcd.conf doesn't load" : why) + ".", {"error"}));
        } else if (keys == "error" || keys == "cancelled") {
            add(keys == "error" ? wrapped("Couldn't download the Roon ARC app's keys: " + jstr(k, "error") + ". Try again, or choose a constants file you have.", {"error"})
                                : wrapped("Download cancelled. Loom ARC needs the Roon ARC app's keys to sign in."));
            add(pill("Try again", true, [] { call("fetchConstants"); }));
            add(pill("Choose file…", false, [] { chooseKeysFile(); }));
        } else {
            add(wrapped("Getting Loom ARC ready…", {"heading"}));
            g_in.bar = gtk_progress_bar_new();
            g_in.barText = wrapped("", {"dim-label", "numeric"});
            add(g_in.bar);
            add(g_in.barText);
            updateKeysBar();
            add(pill("Cancel", false, [] { call("cancelConstants"); }));
        }
        return;
    }
    if (!jstr(se, "error").empty())
        add(wrapped(jstr(se, "error"), {"error"}));
    if (state == "loggedOut") {
        adw_status_page_set_description(page, "Loom ARC plays your Roon library on this device, at home or away. It needs a Roon Server that's set up for Roon ARC.");
        add(pill("Sign in", true, login));
        return;
    }
    if (state == "loggingIn") {
        GtkWidget *spin = adw_spinner_new();
        gtk_widget_set_size_request(spin, 32, 32);
        add(spin);
        add(wrapped(keys == "resolving" ? "Signing in and checking the app's keys with Roon…" : "Signing in…"));
        return;
    }
    adw_status_page_set_description(page, "Finish signing in in your browser. Loom ARC continues by itself.");
    if (url.empty())
        return;
    add(wrapped("If the browser didn't open, open this address:", {"dim-label"}));
    GtkWidget *card = vbox(0);
    addClasses(card, {"card"});
    GtkWidget *addr = label(url, {"caption", "monospace"});
    gtk_label_set_wrap(GTK_LABEL(addr), TRUE);
    gtk_label_set_wrap_mode(GTK_LABEL(addr), PANGO_WRAP_CHAR);
    gtk_label_set_lines(GTK_LABEL(addr), 5);
    gtk_label_set_ellipsize(GTK_LABEL(addr), PANGO_ELLIPSIZE_END);
    gtk_label_set_selectable(GTK_LABEL(addr), TRUE);
    setMargins(addr, sp::m);
    gtk_box_append(GTK_BOX(card), addr);
    add(card);
    add(pill("Open browser", true, [url] { app().openUri(url); }));
    add(pill("Start over", false, login));
}

void fillCores(AdwStatusPage *page, GtkWidget *box)
{
    JsonArray *cores = S().propArr("arc:cores");
    JsonObject *conn = obj("connection");
    adw_status_page_set_icon_name(page, "network-server-symbolic");
    adw_status_page_set_title(page, jlen(cores) ? "Choose your Roon Server" : "No Roon Server found");
    if (!jlen(cores))
        adw_status_page_set_description(page, "Loom ARC lists the Roon Servers of your account.");
    if (!jstr(conn, "error").empty() && jstr(conn, "state") != "connecting")
        gtk_box_append(GTK_BOX(box), wrapped("Couldn't connect to your Roon Server: " + jstr(conn, "error") + ".", {"error"}));
    GtkWidget *g = adw_preferences_group_new();
    for (guint i = 0; i < jlen(cores); ++i) {
        JsonObject *c = jat(cores, i);
        const std::string id = jstr(c, "coreId");
        const bool ok = jstr(c, "accessStatus") == "ok" && jstr(c, "loadStatus") == "ready";
        GtkWidget *row = sui::navRow(jstr(c, "name"), joined({jstr(c, "displayVersion"), ok ? "Online and ready" : joined({jstr(c, "accessStatus"), jstr(c, "loadStatus")}, ", ")}),
                                     [id] {
                                         g_in.askProfile = true;
                                         S().call("chooseCore", J{{"id", id}});
                                     });
        adw_action_row_add_prefix(ADW_ACTION_ROW(row), gtk_image_new_from_icon_name("network-server-symbolic"));
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), row);
    }
    if (jlen(cores))
        gtk_box_append(GTK_BOX(box), g);
    else
        gtk_box_append(GTK_BOX(box), pill("Search again", true, [] { call("discover"); }));
    gtk_box_append(GTK_BOX(box), wrapped("Signed in as " + jstr(obj("session"), "email") + ".", {"dim-label"}));
    gtk_box_append(GTK_BOX(box), pill("Sign out", false, [] { call("logout"); }));
}

void drawStep()
{
    const std::string st = step();
    // everything the screen shows except how far the keys' download is
    std::string now = st + "|" + S().propStr("wrongDaemon") + "|" + S().propStr("arc:loginUrl");
    for (const char *p : {"arc:session", "arc:cores", "arc:connection", "profiles"})
        now += "|" + jsonText(S().prop(p));
    for (const char *p : {"state", "source", "error"})
        now += "|" + jstr(obj("constants"), p);
    if (now == g_in.drawn) {
        updateKeysBar();
        return;
    }
    g_in.drawn = now;
    g_in.bar = g_in.barText = nullptr;
    clearChildren(g_in.holder);
    gtk_widget_set_visible(g_in.root, !st.empty());
    gtk_widget_set_visible(g_in.shell, st.empty());
    if (st.empty())
        return;
    AdwStatusPage *page = ADW_STATUS_PAGE(adw_status_page_new());
    gtk_widget_set_vexpand(GTK_WIDGET(page), TRUE);
    GtkWidget *box = vbox(sp::m);
    if (st == "wrong" || st == "daemon") {
        adw_status_page_set_icon_name(page, "network-offline-symbolic");
        adw_status_page_set_title(page, st == "wrong" ? "This isn't arcd" : "Loom ARC can't reach arcd");
        adw_status_page_set_description(page, st == "wrong" ? S().propStr("wrongDaemon").c_str()
                                                            : "arcd is the part of Loom ARC that talks to Roon and plays the music. Check that it's installed, then open Loom ARC again.");
    } else if (st == "login") {
        fillLogin(page, box);
    } else if (st == "core") {
        fillCores(page, box);
    } else {
        adw_status_page_set_title(page, "Who's listening today?");
        GtkWidget *people = adw_wrap_box_new();
        adw_wrap_box_set_child_spacing(ADW_WRAP_BOX(people), sp::m);
        adw_wrap_box_set_line_spacing(ADW_WRAP_BOX(people), sp::m);
        gtk_widget_set_halign(people, GTK_ALIGN_CENTER);
        JsonArray *ps = S().propArr("profiles");
        for (guint i = 0; i < jlen(ps); ++i) {
            const std::string id = jstr(jat(ps, i), "id"), name = jstr(jat(ps, i), "name");
            GtkWidget *b = gtk_button_new();
            gtk_widget_add_css_class(b, "flat");
            GtkWidget *col = vbox(sp::s);
            setMargins(col, sp::s);
            gtk_box_append(GTK_BOX(col), avatar(name, jstr(jat(ps, i), "image"), 88));
            GtkWidget *l = label(name, {"heading"}, 0.5f);
            gtk_label_set_ellipsize(GTK_LABEL(l), PANGO_ELLIPSIZE_END);
            gtk_label_set_max_width_chars(GTK_LABEL(l), 12);
            gtk_box_append(GTK_BOX(col), l);
            gtk_button_set_child(GTK_BUTTON(b), col);
            onClick(b, [id] {
                g_in.askProfile = false;
                S().call("profile", J{{"id", id}});
                drawStep();
            });
            adw_wrap_box_append(ADW_WRAP_BOX(people), b);
        }
        gtk_box_append(GTK_BOX(box), people);
    }
    GtkWidget *clamp = adw_clamp_new();
    adw_clamp_set_maximum_size(ADW_CLAMP(clamp), 480);
    adw_clamp_set_child(ADW_CLAMP(clamp), box);
    adw_status_page_set_child(page, clamp);
    gtk_box_append(GTK_BOX(g_in.holder), GTK_WIDGET(page));
}

} // namespace

GtkWidget *signInScreen(GtkWidget *shell)
{
    GtkWidget *outer = vbox(0);
    GtkWidget *tv = adw_toolbar_view_new();
    GtkWidget *bar = adw_header_bar_new();
    adw_header_bar_set_title_widget(ADW_HEADER_BAR(bar), adw_window_title_new("Loom ARC", ""));
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), bar);
    g_in.holder = vbox(0);
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), g_in.holder);
    gtk_widget_set_vexpand(tv, TRUE);
    gtk_widget_set_vexpand(shell, TRUE);
    g_in.root = tv;
    g_in.shell = shell;
    gtk_widget_set_name(tv, "arc-sign-in");
    gtk_box_append(GTK_BOX(outer), tv);
    gtk_box_append(GTK_BOX(outer), shell);
    S().watchMany(outer, {"arc:session", "arc:constants", "arc:cores", "arc:connection", "arc:loginUrl", "coreId", "profiles", "wrongDaemon"}, drawStep);
    S().onEvent(outer, "connection", [](JsonObject *) { drawStep(); });
    g_timeout_add(4000, +[](gpointer) -> gboolean {
        g_in.late = true;
        drawStep();
        return G_SOURCE_REMOVE;
    }, nullptr);
    // the download buttons and the Downloads page look at every row
    S().watchModel(outer, "arc:downloads", [](const ModelChange &) { S().ensureAll("arc:downloads"); });
    return outer;
}

// ============================================================================================
// outputs
// ============================================================================================
const std::vector<std::pair<const char *, const char *>> kPresetIcons = {
    {"headphones", "audio-headphones-symbolic"}, {"earbuds", "audio-headset-symbolic"}, {"speaker", "audio-speakers-symbolic"},
    {"smartSpeaker", "loom-smart-speaker-symbolic"}, {"car1", "loom-car-symbolic"}, {"car2", "loom-van-symbolic"},
    {"usbDAC", "audio-card-symbolic"}, {"genericBluetooth", "bluetooth-symbolic"}, {"usbDrive", "drive-harddisk-usb-symbolic"},
    {"phone", "phone-symbolic"}, {"tablet", "tablet-symbolic"}, {"chromecast", "tv-symbolic"}, {"airplay", "network-wireless-symbolic"},
    {"hdmi", "video-display-symbolic"}, {"custom", "emblem-system-symbolic"}};
const char *presetIcon(const std::string &wire)
{
    for (const auto &[w, icon] : kPresetIcons)
        if (wire == w)
            return icon;
    return "audio-speakers-symbolic";
}

namespace {
JsonObject *outputRow(const std::string &id)
{
    JsonArray *rows = jarr(obj("outputs"), "rows");
    for (guint i = 0; i < jlen(rows); ++i)
        if (jstr(jat(rows, i), "id") == id)
            return jat(rows, i);
    return nullptr;
}
} // namespace

// This machine's outputs: the system's default, PipeWire's sinks and the sound cards themselves. The bit-perfect switch of the
// one in use is under the list.
void fillOutputs(GtkWidget *box, GtkWidget *popover)
{
    clearChildren(box);
    JsonObject *o = obj("outputs");
    const std::string selected = jstr(o, "selected");
    JsonArray *rows = jarr(o, "rows");
    GtkWidget *g = adw_preferences_group_new();
    auto add = [&](const std::string &id, const char *icon, const std::string &title, const std::string &sub, bool here) {
        GtkWidget *row = sui::actionRow(title, sub);
        adw_action_row_add_prefix(ADW_ACTION_ROW(row), gtk_image_new_from_icon_name(icon));
        if (id == selected)
            adw_action_row_add_suffix(ADW_ACTION_ROW(row), sui::checkMark());
        gtk_widget_set_sensitive(row, here);
        gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), TRUE);
        gtk_widget_set_name(row, ("arc-output-" + id).c_str());
        on(row, "activated", [id, popover] {
            gtk_popover_popdown(GTK_POPOVER(popover));
            call("setOutput", J{{"id", id}});
        });
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), row);
    };
    std::string standard;
    for (guint i = 0; i < jlen(rows); ++i)
        if (jbool(jat(rows, i), "isDefault"))
            standard = jstr(jat(rows, i), "name");
    add("default", "audio-volume-high-symbolic", "System default", standard, true);
    for (guint i = 0; i < jlen(rows); ++i) {
        JsonObject *r = jat(rows, i);
        const bool here = jbool(r, "available", true);
        add(jstr(r, "id"), presetIcon(jstr(r, "icon")), jstr(r, "name"),
            joined({here ? "" : "Not connected", jstr(r, "kind") == "alsa" ? "Sound card, no other app can play" : "", jbool(r, "bitPerfect") ? "Bit-perfect" : ""}), here);
    }
    GtkWidget *sw = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_propagate_natural_height(GTK_SCROLLED_WINDOW(sw), TRUE);
    gtk_scrolled_window_set_max_content_height(GTK_SCROLLED_WINDOW(sw), 420);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sw), g);
    gtk_box_append(GTK_BOX(box), sw);
    const std::string used = jstr(o, "id");
    if (JsonObject *u = outputRow(used)) {
        GtkWidget *b = adw_preferences_group_new();
        gtk_widget_set_margin_top(b, sp::s);
        GtkWidget *row = muse::switchRow("arc-bit-perfect", "Bit-perfect",
                                         jstr(u, "kind") == "alsa"
                                             ? "Tracks go to the sound card unchanged. MUSE and volume leveling are skipped."
                                             : "Tracks go out unchanged at 100 % volume, so turn your amplifier down first. MUSE and volume leveling are skipped, and other apps can't use this output while music plays.",
                                         jbool(u, "bitPerfect"), [used](bool v) { call("setOutputOptions", J{{"id", used}, {"bitPerfect", v}}); });
        adw_action_row_set_subtitle_lines(ADW_ACTION_ROW(row), 0);
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(b), row);
        gtk_box_append(GTK_BOX(box), b);
    }
}

std::string outputName()
{
    JsonObject *u = outputRow(jstr(obj("outputs"), "id"));
    return u ? jstr(u, "name") : "No output";
}

GtkWidget *outputButton(bool showName)
{
    GtkWidget *mb = gtk_menu_button_new();
    gtk_widget_set_valign(mb, GTK_ALIGN_CENTER);
    GtkWidget *content = adw_button_content_new();
    adw_button_content_set_can_shrink(ADW_BUTTON_CONTENT(content), TRUE);
    gtk_menu_button_set_child(GTK_MENU_BUTTON(mb), content);
    GtkWidget *pop = gtk_popover_new();
    adaptivePopover(pop, "Outputs");
    GtkWidget *box = vbox(sp::s);
    setMargins(box, sp::s);
    gtk_widget_set_size_request(box, 360, -1);
    GtkWidget *clamp = adw_clamp_new();   // the long line under "Bit-perfect" wraps instead of widening the popover
    adw_clamp_set_maximum_size(ADW_CLAMP(clamp), 400);
    adw_clamp_set_child(ADW_CLAMP(clamp), box);
    gtk_popover_set_child(GTK_POPOVER(pop), clamp);
    gtk_menu_button_set_popover(GTK_MENU_BUTTON(mb), pop);
    on(pop, "show", [box, pop] { fillOutputs(box, pop); });
    S().watch(mb, "arc:outputs", [mb, content, box, pop, showName] {
        JsonObject *u = outputRow(jstr(obj("outputs"), "id"));
        const std::string name = outputName();
        adw_button_content_set_icon_name(ADW_BUTTON_CONTENT(content), presetIcon(jstr(u, "icon")));
        adw_button_content_set_label(ADW_BUTTON_CONTENT(content), showName ? name.c_str() : "");
        gtk_widget_set_tooltip_text(mb, ("Output: " + name).c_str());
        if (gtk_widget_get_visible(pop))
            fillOutputs(box, pop);
    });
    return mb;
}

// ============================================================================================
// Continue Listening
// ============================================================================================
// What another zone or device was playing, to go on with here.
GtkWidget *continueCard()
{
    GtkWidget *card = hboxFocus(sp::m);
    addClasses(card, {"card", "activatable"});
    gtk_widget_set_name(card, "arc-continue");
    GtkWidget *art = cover("", 80);
    setMargins(art, sp::m, 0, sp::m, sp::m);
    gtk_box_append(GTK_BOX(card), art);
    GtkWidget *col = vbox(sp::xs);
    gtk_widget_set_valign(col, GTK_ALIGN_CENTER);
    gtk_widget_set_hexpand(col, TRUE);
    GtkWidget *title = label("", {"heading"}), *sub = label("", {"dim-label"}), *left = label("", {"dim-label", "caption"});
    gtk_box_append(GTK_BOX(col), label("Continue listening", {"caption-heading", "accent"}));
    for (GtkWidget *l : {title, sub, left}) {
        gtk_label_set_ellipsize(GTK_LABEL(l), PANGO_ELLIPSIZE_END);
        gtk_box_append(GTK_BOX(col), l);
    }
    gtk_box_append(GTK_BOX(card), col);
    GtkWidget *play = iconButton("media-playback-start-symbolic", "Continue", {"circular", "suggested-action"});
    GtkWidget *close = iconButton("window-close-symbolic", "Dismiss", {"circular", "flat"});
    gtk_widget_set_margin_end(close, sp::m);
    for (GtkWidget *b : {play, close}) {
        gtk_widget_set_valign(b, GTK_ALIGN_CENTER);
        gtk_box_append(GTK_BOX(card), b);
    }
    onClick(play, [] { call("continueFrom"); });
    onClick(close, [] { call("dismissContinueListening"); });
    onActivate(card, [] { call("continueFrom"); });
    S().watch(card, "arc:continueListening", [card, art, title, sub, left] {
        JsonObject *c = obj("continueListening");
        JsonArray *ids = jarr(c, "trackIds");
        gtk_widget_set_visible(card, ids != nullptr);
        if (!ids)
            return;
        coverSetKey(art, jstr(c, "image"));
        gtk_label_set_text(GTK_LABEL(title), jstr(c, "title").c_str());
        gtk_label_set_text(GTK_LABEL(sub), jstr(c, "subtitle").c_str());
        gtk_widget_set_visible(sub, !jstr(c, "subtitle").empty());
        const gint64 n = std::max<gint64>(0, gint64(jlen(ids)) - jint(c, "index", 0));
        gtk_label_set_text(GTK_LABEL(left), joined({std::to_string(n) + (n == 1 ? " track left" : " tracks left"),
                                                    jstr(c, "zoneName").empty() ? "" : "from " + jstr(c, "zoneName")}).c_str());
        setKeyboardStopName(card, "Continue listening to " + jstr(c, "title"));
    });
    // What there is to continue is asked for when Home opens, and again for another profile or server.
    auto asked = std::make_shared<std::string>();
    S().watchMany(card, {"arc:connection", "coreId", "profileId"}, [asked] {
        const std::string who = jstr(obj("connection"), "state") + "/" + S().propStr("coreId") + "/" + S().propStr("profileId");
        if (who == *asked)
            return;
        *asked = who;
        if (hasPrefix(who, "connected/"))
            request("continueListening", J(), [](bool, JsonNode *) {});
    });
    return card;
}

// ============================================================================================
// Settings
// ============================================================================================
GtkWidget *wordRow(GtkWidget *group, const char *title, const char *subtitle, const arcwords::Words &words, std::function<std::string()> get,
                   std::function<void(const std::string &)> set, std::initializer_list<const char *> props)
{
    std::vector<sui::Choice> choices;
    for (const auto &w : words)
        choices.push_back({w.text, w.value});
    return sui::comboRow(group, title, subtitle, choices, std::move(get), std::move(set), props);
}

namespace {
void askDisconnect()
{
    sui::confirm("Disconnect?", "Playback stops, and you choose a Roon Server again. Your downloads stay on this device.", "Disconnect", false,
                 [] { S().call("disconnectCore"); });
}
void askSignOut()
{
    sui::confirm("Sign out?", "Loom ARC forgets your Roon account on this device.", "Sign out", true, [] { call("logout"); });
}
void askRemoveAll()
{
    sui::confirm("Remove all downloads?", "Everything you downloaded is deleted from this device, Smart Downloads too.", "Remove", true, [] { call("removeAllDownloads"); });
}

GtkWidget *buttonRow(GtkWidget *g, const char *title, const char *subtitle, const char *button, std::function<void()> fn, GtkWidget **out = nullptr)
{
    GtkWidget *row = sui::actionRow(title, subtitle);
    GtkWidget *b = sui::rowButton(button, std::move(fn));
    adw_action_row_add_suffix(ADW_ACTION_ROW(row), b);
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), row);
    if (out)
        *out = b;
    return row;
}
} // namespace

// The Roon Server and the account it comes from, who listens, Offline mode, and the ways out.
GtkWidget *accountTab()
{
    GtkWidget *page = adw_preferences_page_new();
    GtkWidget *g = sui::group(page, "Roon Server");
    GtkWidget *core = sui::actionRow("");
    adw_action_row_add_prefix(ADW_ACTION_ROW(core), gtk_image_new_from_icon_name("network-server-symbolic"));
    GtkWidget *re = sui::rowButton("Reconnect", [] { S().call("reconnect"); });
    adw_action_row_add_suffix(ADW_ACTION_ROW(core), re);
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), core);
    sui::switchRow(g, "Offline mode", "Only your downloads play, and nothing is sent to your Roon Server.", [] { return jbool(obj("offline"), "forced"); },
                   [](bool v) { call("setOfflineMode", J{{"on", v}}); }, {"arc:offline"});
    GtkWidget *sync = nullptr;
    buttonRow(g, "Sync now", "Get your library's changes from the Roon Server.", "Sync",
              [] { request("sync", J(), [](bool ok, JsonNode *v) { say(ok ? "Your library is syncing." : jstr(v)); }); }, &sync);
    buttonRow(g, "Disconnect", "Choose a different Roon Server.", "Disconnect", askDisconnect);
    S().watchMany(core, {"coreId", "coreName", "coreVersion", "arc:connection", "arc:offline", "arc:cores"}, [core, re, sync] {
        JsonObject *c = nullptr, *conn = obj("connection");
        JsonArray *cs = S().propArr("arc:cores");
        for (guint i = 0; i < jlen(cs); ++i)
            if (jstr(jat(cs, i), "coreId") == S().propStr("coreId"))
                c = jat(cs, i);
        const std::string name = S().propStr("coreName").empty() ? jstr(c, "name") : S().propStr("coreName");
        const std::string state = jstr(conn, "state");
        const bool forced = jbool(obj("offline"), "forced");
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(core), name.empty() ? "No Roon Server" : name.c_str());
        std::string sub = joined({S().propStr("coreVersion").empty() ? jstr(c, "displayVersion") : S().propStr("coreVersion"),
                                  forced ? "Offline mode is on" : state == "connected" ? "Connected" : state == "connecting" ? "Connecting…"
                                  : state == "unreachable" ? "Can't be reached, trying again" : state == "error" ? "Error" : state == "idle" ? "Not connected" : ""});
        if (!jstr(conn, "error").empty())
            sub += "\n" + jstr(conn, "error");
        sui::setSubtitle(core, sub);
        gtk_widget_set_visible(re, state != "connected" && !forced);
        gtk_widget_set_sensitive(sync, state == "connected");
    });

    GtkWidget *people = sui::group(page, "Profile", "Library, history and picks are this profile's.");
    sui::dynamicRows(people, {"profiles", "profileId"}, [people](std::vector<GtkWidget *> &rows) {
        JsonArray *ps = S().propArr("profiles");
        gtk_widget_set_visible(people, jlen(ps) > 0);
        for (guint i = 0; i < jlen(ps); ++i) {
            JsonObject *p = jat(ps, i);
            const std::string id = jstr(p, "id");
            const bool me = id == S().propStr("profileId");
            GtkWidget *row = sui::actionRow(jstr(p, "name"));
            adw_action_row_add_prefix(ADW_ACTION_ROW(row), avatar(jstr(p, "name"), jstr(p, "image"), 32));
            if (me)
                adw_action_row_add_suffix(ADW_ACTION_ROW(row), sui::checkMark());
            gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), !me);
            on(row, "activated", [id] { S().call("profile", J{{"id", id}}); });
            rows.push_back(row);
        }
    });

    GtkWidget *acc = sui::group(page, "Roon account");
    GtkWidget *who = sui::actionRow("Signed in as");
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(acc), who);
    S().watch(who, "arc:session", [who] { sui::setSubtitle(who, jstr(obj("session"), "email")); });
    arcwords::Words langs;
    JsonArray *av = jarr(obj("browseSettings"), "availableUiLanguages");
    for (const auto &w : arcwords::kLanguages)
        for (guint i = 0; i < jlen(av); ++i)
            if (jstrAt(av, i) == w.value)
                langs.push_back(w);
    if (langs.empty())
        langs.push_back({"en", "English"});
    wordRow(acc, "Language of Roon's texts", "Genres, roles and other names your Roon Server sends.", langs,
            [] { return jstr(obj("browseSettings"), "uiLanguage").empty() ? std::string("en") : jstr(obj("browseSettings"), "uiLanguage"); },
            [](const std::string &v) { call("setBrowseSettings", J{{"uiLanguage", v}}); }, {"arc:browseSettings"});
    buttonRow(acc, "Sign out", "Loom ARC forgets your Roon account on this device.", "Sign out", askSignOut);
    return page;
}

// Streaming quality per kind of network, volume leveling, and the downloads' quality, network and storage.
GtkWidget *playbackTab()
{
    GtkWidget *page = adw_preferences_page_new();
    GtkWidget *g = sui::group(page, "Streaming");
    const auto byHand = [] { return !jbool(obj("player"), "qualityAuto", true); };
    GtkWidget *autoRow = sui::switchRow(g, "Automatically pick best quality", nullptr, [byHand] { return !byHand(); },
                                        [](bool v) { call("setStreamingQuality", J{{"auto", v}}); }, {"arc:player"});
    GtkWidget *wifi = wordRow(g, "Wi-Fi and cable", nullptr, arcwords::kQuality, [] { return jstr(obj("player"), "wifiQuality"); },
                              [](const std::string &v) { call("setStreamingQuality", J{{"wifi", v}}); }, {"arc:player"});
    GtkWidget *cell = wordRow(g, "Metered connections", nullptr, arcwords::kQuality, [] { return jstr(obj("player"), "cellularQuality"); },
                              [](const std::string &v) { call("setStreamingQuality", J{{"cellular", v}}); }, {"arc:player"});
    wordRow(g, "Volume leveling", nullptr, arcwords::kLeveling, [] { return jstr(obj("player"), "volumeLeveling").empty() ? std::string("auto") : jstr(obj("player"), "volumeLeveling"); },
            [](const std::string &v) { call("setReplayGain", J{{"mode", v}}); }, {"arc:player"});

    GtkWidget *d = sui::group(page, "Downloads");
    GtkWidget *metered = sui::switchRow(d, "Don't download on metered connections", nullptr, [] { return jbool(obj("downloads"), "wifiOnly", true); },
                                        [](bool v) { call("setDownloadSettings", J{{"wifiOnly", v}}); }, {"arc:downloads"});
    wordRow(d, "Download quality", nullptr, arcwords::kQuality, [] { return jstr(obj("downloads"), "quality"); },
            [](const std::string &v) { call("setDownloadSettings", J{{"quality", v}}); }, {"arc:downloads"});
    GtkWidget *smart = sui::navRow("Smart Downloads", "", [] {
        adw_dialog_close(sui::dialog());
        app().go("smartdownloads");
    });
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(d), smart);
    GtkWidget *room = sui::actionRow("Storage");
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(d), room);
    GtkWidget *remove = nullptr;
    buttonRow(d, "Remove all downloads", "", "Remove", askRemoveAll, &remove);
    S().watchMany(page, {"arc:player", "arc:downloads", "arc:environment"}, [=] {
        JsonObject *dl = obj("downloads"), *sd = jobj(dl, "smart"), *st = jobj(dl, "storage"), *n = jobj(dl, "counts");
        const std::string now = jstr(obj("player"), "quality");
        const char *here = jstr(obj("environment"), "network") == "cellular" ? "This connection is metered." : "";
        sui::setSubtitle(autoRow, !byHand() && !now.empty() ? "Now: " + arcwords::text(arcwords::kQuality, now) + "." : "");
        gtk_widget_set_visible(wifi, byHand());
        gtk_widget_set_visible(cell, byHand());
        sui::setSubtitle(cell, here);
        sui::setSubtitle(metered, here);
        sui::setSubtitle(smart, jbool(sd, "enabled") ? "On, up to " + arcwords::bytes(jnum(sd, "maxTotalContentSize")) + "." : "Off");
        sui::setSubtitle(room, arcwords::bytes(jnum(st, "roonBytes")) + " of downloads, " + arcwords::bytes(jnum(st, "freeBytes")) + " free.");
        gtk_widget_set_sensitive(remove, jint(n, "completed", 0) + jint(n, "queued", 0) + jint(n, "failed", 0) > 0);
    });
    return page;
}

bool shot(const std::string &what)
{
    if (what == "cellular")
        askCellular("album", "", 734003200);
    else if (what == "signout")
        askSignOut();
    else if (what == "disconnect")
        askDisconnect();
    else if (what == "removeall")
        askRemoveAll();
    else if (what == "login" || what == "core" || what == "profile" || what == "daemon") {
        g_in.shot = what;
        drawStep();
    } else
        return false;
    return true;
}

} // namespace loom::gtk::arc
