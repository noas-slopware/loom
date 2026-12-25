// Signing in, over the props `onboarding` and `signIn`:
//   the screen for a server without an account or a license (login.broo win_login, win_nolicense), drawn into the shell's screen;
//   the dialog of one service (settings.broo dialog_setup_tidal / _kkbox / _nugs, win_editaccountinfo,
//   win_listenbrainz_account_info, dialog_dropbox_auth_code): the browser for TIDAL, KKBOX and nugs, a name and password for
//   Qobuz, a user token for ListenBrainz, a code from Dropbox;
//   the list of streaming services for the setup wizard (win_wizard_streaming).
#include "wizards.h"
#include "spacing.h"

#include "app.h"
#include "pages/lists.h"
#include "pages/settings.h"
#include "sandbox.h"
#include "widgets.h"

#include <adwaita.h>

#include <algorithm>
#include <memory>

namespace loom::gtk {

namespace {

Store &S() { return app().store; }
bool g_asked = false;       // "Log in" was pressed in this window: only then does it open the browser
bool g_paste = false;       // the field for the address the browser stopped at
GtkWidget *g_holder = nullptr;   // the shell's screen, there as long as the window
std::string g_bump;         // the server to disconnect

GtkWidget *wrapped(const std::string &text, std::initializer_list<const char *> classes = {})
{
    GtkWidget *l = label(text, classes, 0.5f);
    gtk_label_set_wrap(GTK_LABEL(l), TRUE);
    gtk_label_set_justify(GTK_LABEL(l), GTK_JUSTIFY_CENTER);
    return l;
}

GtkWidget *button(const char *text, std::initializer_list<const char *> classes, const char *name, std::function<void()> fn)
{
    GtkWidget *b = gtk_button_new_with_label(text);
    addClasses(b, classes);
    gtk_widget_set_halign(b, GTK_ALIGN_CENTER);
    gtk_widget_set_name(b, name);
    onClick(b, std::move(fn));
    return b;
}

// Buttons side by side, on more lines where the window is narrow.
GtkWidget *buttons()
{
    GtkWidget *w = adw_wrap_box_new();
    adw_wrap_box_set_child_spacing(ADW_WRAP_BOX(w), sp::s);
    adw_wrap_box_set_line_spacing(ADW_WRAP_BOX(w), sp::s);
    adw_wrap_box_set_align(ADW_WRAP_BOX(w), 0.5f);
    return w;
}

GtkWidget *spinner()
{
    GtkWidget *s = adw_spinner_new();
    gtk_widget_set_size_request(s, 32, 32);
    gtk_widget_set_halign(s, GTK_ALIGN_CENTER);
    return s;
}

void fillLogin(AdwStatusPage *page, GtkWidget *box, JsonObject *login)
{
    const std::string state = jstr(login, "state"), url = jstr(login, "url");
    const bool supported = jbool(login, "supported", true);
    auto add = [box](GtkWidget *w) { gtk_box_append(GTK_BOX(box), w); };
    adw_status_page_set_icon_name(page, "avatar-default-symbolic");
    adw_status_page_set_title(page, "Log in to Roon");
    if (state == "waiting") {
        adw_status_page_set_description(page, "Finish logging in in your browser. Loom continues by itself.");
        if (g_asked) {
            g_asked = false;
            app().openUri(url);
        }
        GtkWidget *row = buttons();
        adw_wrap_box_append(ADW_WRAP_BOX(row), button("Cancel", {"pill"}, "account-cancel", [] { S().call("accountSignInCancel"); }));
        adw_wrap_box_append(ADW_WRAP_BOX(row), button("Open browser again", {"pill"}, "account-browser", [url] { app().openUri(url); }));
        add(row);
        if (g_paste) {
            add(wrapped("Copy the address the browser stopped at (it starts with roon://login) and paste it here.", {"dim-label"}));
            GtkWidget *entry = gtk_entry_new();
            gtk_entry_set_placeholder_text(GTK_ENTRY(entry), "roon://login?code=…");
            gtk_widget_set_name(entry, "account-paste");
            on(entry, "activate", [entry] { S().call("accountSignInCode", J{{"url", std::string(gtk_editable_get_text(GTK_EDITABLE(entry)))}}); });
            add(entry);
            add(button("Continue", {"pill"}, "account-continue", [entry] { S().call("accountSignInCode", J{{"url", std::string(gtk_editable_get_text(GTK_EDITABLE(entry)))}}); }));
        } else {
            GtkWidget *b = button("The browser is done, but nothing happens", {"flat", "accent"}, "account-stuck", [] {
                g_paste = true;
                // The screen is drawn again, once this click is through.
                g_idle_add_once(+[](gpointer) {
                    if (accountScreenDue() && g_holder)
                        fillAccountScreen(g_holder);
                }, nullptr);
            });
            add(b);
        }
        return;
    }
    g_paste = false;
    adw_status_page_set_description(page, (jstr(login, "text") + " If you already have a Roon account, log in now.").c_str());
    if (!jstr(login, "error").empty())
        add(wrapped(jstr(login, "error"), {"error"}));
    if (!supported)
        add(wrapped("This Roon Server is too old for signing in from Loom. Update it first.", {"warning"}));
    if (state == "starting" || state == "checking") {
        add(spinner());
        if (state == "checking")
            add(wrapped("Logging in…"));
        return;
    }
    GtkWidget *b = button("Log in", {"pill", "suggested-action"}, "account-login", [] {
        g_asked = true;
        S().call("accountSignIn");
    });
    gtk_widget_set_sensitive(b, supported);
    add(b);
}

void fillLicense(AdwStatusPage *page, GtkWidget *box, JsonObject *lic)
{
    const std::string kind = jstr(lic, "kind");
    const bool busy = jbool(lic, "busy"), move = kind == "move";
    auto add = [box](GtkWidget *w) { gtk_box_append(GTK_BOX(box), w); };
    adw_status_page_set_icon_name(page, kind == "offline" ? "network-offline-symbolic" : "network-server-symbolic");
    adw_status_page_set_title(page, jstr(lic, "title").c_str());
    adw_status_page_set_description(page, jstr(lic, "text").c_str());
    if (!jstr(lic, "error").empty())
        add(wrapped(jstr(lic, "error"), {"error"}));
    GtkWidget *go = nullptr;
    if (move) {
        go = button("Switch", {"pill", "suggested-action"}, "license-switch", [] { S().call("accountUseMachine", J{{"id", g_bump}}); });
        JsonArray *ms = jarr(lic, "machines");
        bool known = false;
        for (guint i = 0; i < jlen(ms); ++i)
            known = known || jstr(jat(ms, i), "id") == g_bump;
        if (!known)
            g_bump = jlen(ms) == 1 ? jstr(jat(ms, 0), "id") : "";
        GtkWidget *g = adw_preferences_group_new();
        GtkWidget *first = nullptr;
        for (guint i = 0; i < jlen(ms); ++i) {
            const std::string id = jstr(jat(ms, i), "id");
            GtkWidget *row = adw_action_row_new();
            adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
            adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), jstr(jat(ms, i), "name").c_str());
            adw_action_row_set_subtitle(ADW_ACTION_ROW(row), "Currently connected");
            GtkWidget *check = gtk_check_button_new();
            gtk_widget_set_valign(check, GTK_ALIGN_CENTER);
            if (first)
                gtk_check_button_set_group(GTK_CHECK_BUTTON(check), GTK_CHECK_BUTTON(first));
            else
                first = check;
            gtk_check_button_set_active(GTK_CHECK_BUTTON(check), id == g_bump);
            on(check, "toggled", [check, id, go, busy] {
                if (gtk_check_button_get_active(GTK_CHECK_BUTTON(check))) {
                    g_bump = id;
                    gtk_widget_set_sensitive(go, !busy);
                }
            });
            adw_action_row_add_prefix(ADW_ACTION_ROW(row), check);
            adw_action_row_set_activatable_widget(ADW_ACTION_ROW(row), check);
            adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), row);
        }
        add(g);
        add(wrapped("Your new server: " + (jstr(lic, "server").empty() ? std::string("Roon Server") : jstr(lic, "server"))));
        gtk_widget_set_sensitive(go, !busy && !g_bump.empty());
    }
    if (busy)
        add(spinner());
    GtkWidget *row = buttons();
    GtkWidget *retry = button("Retry", {"pill"}, "license-retry", [] { S().call("accountRetry"); });
    if (!move)
        gtk_widget_add_css_class(retry, "suggested-action");
    gtk_widget_set_sensitive(retry, !busy);
    adw_wrap_box_append(ADW_WRAP_BOX(row), button("Not right now", {"pill"}, "license-later", [] { S().call("accountLater"); }));
    adw_wrap_box_append(ADW_WRAP_BOX(row), retry);
    if (go)
        adw_wrap_box_append(ADW_WRAP_BOX(row), go);
    add(row);
}

} // namespace

bool accountScreenDue()
{
    const std::string step = jstr(S().propObj("onboarding"), "step");
    return step == "login" || step == "license";
}

void fillAccountScreen(GtkWidget *holder)
{
    g_holder = holder;
    clearChildren(holder);
    JsonObject *ob = S().propObj("onboarding");
    const bool login = jstr(ob, "step") == "login";
    AdwStatusPage *page = ADW_STATUS_PAGE(adw_status_page_new());
    gtk_widget_set_vexpand(GTK_WIDGET(page), TRUE);
    GtkWidget *box = vbox(sp::m);
    if (login)
        fillLogin(page, box, jobj(ob, "login"));
    else
        fillLicense(page, box, jobj(ob, "license"));
    GtkWidget *others = buttons();
    adw_wrap_box_append(ADW_WRAP_BOX(others), login ? button("Restore a backup", {"flat"}, "account-restore", [] { openSettings("core/backups"); })
                                                    : button("Log out", {"flat"}, "account-logout", [] { S().call("accountSignOut"); }));
    adw_wrap_box_append(ADW_WRAP_BOX(others), button("Select a different Roon Server", {"flat"}, "switch-core", [] { openSettings("core"); }));
    gtk_box_append(GTK_BOX(box), others);
    GtkWidget *clamp = adw_clamp_new();
    adw_clamp_set_maximum_size(ADW_CLAMP(clamp), 480);
    adw_clamp_set_child(ADW_CLAMP(clamp), box);
    adw_status_page_set_child(page, clamp);
    gtk_box_append(GTK_BOX(holder), GTK_WIDGET(page));
}

// --- one service ---------------------------------------------------------------------------------------------------------

namespace {

JsonObject *serviceRow(const std::string &id)
{
    JsonArray *list = S().propArr("serviceLogins");
    for (guint i = 0; i < jlen(list); ++i)
        if (jstr(jat(list, i), "id") == id)
            return jat(list, i);
    return nullptr;
}

struct SignIn {
    std::string id, name, how, url;
    bool asked = false;      // the browser opens once per press
    AdwDialog *dialog = nullptr;
    GtkWidget *text, *link, *spin, *fields, *user = nullptr, *secret = nullptr, *error, *cancel, *code, *go, *done;
    std::string state;

    bool working() const { return state == "starting" || state == "checking"; }
    bool typing() const { return how == "password" || how == "token" || (how == "code" && !state.empty() && state != "starting"); }
    static std::string of(GtkWidget *e) { return e ? gtk_editable_get_text(GTK_EDITABLE(e)) : ""; }

    void sensitive()
    {
        gtk_widget_set_sensitive(go, !working() && (!typing() || (!of(secret).empty() && (how != "password" || !of(user).empty()))));
    }
    void begin()
    {
        asked = true;
        S().call("serviceSignIn", J{{"id", id}});
    }
    void press()
    {
        if (!gtk_widget_get_sensitive(go))
            return;
        if (!typing())
            return begin();
        J args{{"id", id}};
        if (how == "password") {
            args.set("username", of(user));
            args.set("password", of(secret));
        } else {
            args.set(how == "token" ? "token" : "code", of(secret));
        }
        S().call("serviceLogin", args);
        gtk_editable_set_text(GTK_EDITABLE(secret), "");
    }
    void update()
    {
        JsonObject *now = S().propObj("signIn");
        const bool mine = jstr(now, "id") == id;
        state = mine ? jstr(now, "state") : "";
        url = mine ? jstr(now, "url") : "";
        const std::string why = mine ? jstr(now, "error") : "";
        if (asked && !url.empty()) {
            asked = false;
            app().openUri(url);
        }
        const bool ok = state == "done", waiting = state == "waiting";
        gtk_label_set_text(GTK_LABEL(text), ok ? "Successfully signed in."
                           : waiting ? (how == "code" ? std::string("Dropbox is open in your browser. Paste its code here.") : "Waiting for " + name + " login").c_str()
                           : how == "browser" ? ("If you already have a " + name + " account, log in now.").c_str()
                           : how == "password" ? ("Enter your " + name + " email and password:").c_str()
                           : how == "token" ? "Get your user token from ListenBrainz.org > Settings > User Token."
                           : "Loom opens Dropbox in your browser. Allow Roon to use your account, then paste the code Dropbox gives you here.");
        gtk_widget_set_visible(link, waiting && !url.empty());
        gtk_widget_set_visible(spin, working() || (waiting && how == "browser"));
        gtk_widget_set_visible(fields, !ok && typing());
        gtk_widget_set_sensitive(fields, !working());
        gtk_label_set_text(GTK_LABEL(error), why.c_str());
        gtk_widget_set_visible(error, !why.empty());
        gtk_widget_set_visible(cancel, !ok);
        gtk_widget_set_visible(code, how == "code" && !ok && !state.empty() && !working());
        gtk_widget_set_visible(go, !ok && (typing() || !waiting));
        gtk_button_set_label(GTK_BUTTON(go), typing() && how == "code" ? "Submit" : state == "failed" && !typing() ? "Retry" : "Log in");
        gtk_widget_set_visible(done, ok);
        sensitive();
    }
};

} // namespace

void openServiceSignIn(const std::string &id)
{
    JsonObject *row = serviceRow(id);
    if (!row)
        return;
    auto w = std::make_shared<SignIn>();
    w->id = id;
    w->name = jstr(row, "name");
    w->how = jstr(row, "signInHow");
    S().call("serviceSignInClear");
    w->dialog = adw_dialog_new();
    adw_dialog_set_title(w->dialog, w->name.c_str());
    adw_dialog_set_content_width(w->dialog, 420);
    GtkWidget *tv = adw_toolbar_view_new();
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), adw_header_bar_new());
    GtkWidget *box = vbox(sp::m);
    setMargins(box, sp::l);
    w->text = label("", {});
    gtk_label_set_wrap(GTK_LABEL(w->text), TRUE);
    gtk_box_append(GTK_BOX(box), w->text);
    w->link = button("Click here if you weren't redirected", {"flat", "accent"}, "signin-link", [w] { app().openUri(w->url); });
    gtk_widget_set_halign(w->link, GTK_ALIGN_START);
    gtk_box_append(GTK_BOX(box), w->link);
    w->spin = spinner();
    gtk_box_append(GTK_BOX(box), w->spin);
    w->fields = adw_preferences_group_new();
    if (w->how != "browser") {
        if (w->how == "password") {
            w->user = adw_entry_row_new();
            adw_preferences_row_set_title(ADW_PREFERENCES_ROW(w->user), "Email");
            gtk_text_set_input_purpose(GTK_TEXT(gtk_editable_get_delegate(GTK_EDITABLE(w->user))), GTK_INPUT_PURPOSE_EMAIL);
            gtk_editable_set_text(GTK_EDITABLE(w->user), jstr(row, "username").c_str());
            gtk_widget_set_name(w->user, "signin-user");
            adw_preferences_group_add(ADW_PREFERENCES_GROUP(w->fields), w->user);
        }
        w->secret = w->how == "code" ? adw_entry_row_new() : adw_password_entry_row_new();
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(w->secret), w->how == "password" ? "Password" : w->how == "token" ? "User Token" : "Authentication code");
        gtk_widget_set_name(w->secret, "signin-secret");
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(w->fields), w->secret);
        for (GtkWidget *e : {w->user, w->secret})
            if (e) {
                on(e, "changed", [p = w.get()] { p->sensitive(); });
                on(e, "entry-activated", [p = w.get()] { p->press(); });
            }
    }
    gtk_box_append(GTK_BOX(box), w->fields);
    w->error = label("", {"error"});
    gtk_label_set_wrap(GTK_LABEL(w->error), TRUE);
    gtk_box_append(GTK_BOX(box), w->error);
    GtkWidget *row2 = hbox(sp::s);
    gtk_widget_set_halign(row2, GTK_ALIGN_END);
    SignIn *p = w.get();   // the dialog keeps it: see the "loom-signin" data
    w->cancel = button("Cancel", {}, "signin-cancel", [p] { adw_dialog_close(p->dialog); });
    w->code = button("I need a code", {}, "signin-code", [p] { p->begin(); });
    w->go = button("Log in", {"suggested-action"}, "signin-go", [p] { p->press(); });
    w->done = button("Done", {"suggested-action"}, "signin-done", [p] { adw_dialog_close(p->dialog); });
    for (GtkWidget *b : {w->cancel, w->code, w->go, w->done})
        gtk_box_append(GTK_BOX(row2), b);
    gtk_box_append(GTK_BOX(box), row2);
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), box);
    adw_dialog_set_child(w->dialog, tv);
    g_object_set_data_full(G_OBJECT(w->dialog), "loom-signin", new std::shared_ptr<SignIn>(w), +[](gpointer d) { delete static_cast<std::shared_ptr<SignIn> *>(d); });
    on(w->dialog, "closed", [p] { S().call(p->state == "starting" || p->state == "waiting" ? "serviceSignInCancel" : "serviceSignInClear"); });
    S().watch(box, "signIn", [p] { p->update(); });
    app().present(w->dialog);
    if (GtkWidget *f = w->user && SignIn::of(w->user).empty() ? w->user : w->how == "password" || w->how == "token" ? w->secret : nullptr)
        gtk_widget_grab_focus(f);
}

void fillServiceLogins(GtkWidget *group)
{
    sui::dynamicRows(group, {"serviceLogins"}, [](std::vector<GtkWidget *> &rows) {
        for (const char *id : {"tidal", "qobuz", "kkbox", "nugs"}) {
            JsonObject *s = serviceRow(id);
            if (!s || jstr(s, "status") == "NotSupported")
                continue;
            GtkWidget *row = adw_action_row_new();
            adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
            adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), jstr(s, "name").c_str());
            const std::string sub = jbool(s, "signedIn") ? jstr(s, "username") : jstr(s, "status") == "NoAccountConfigured" ? "" : jstr(s, "statusText");
            if (!sub.empty())
                adw_action_row_set_subtitle(ADW_ACTION_ROW(row), sub.c_str());
            if (jbool(s, "signedIn")) {
                GtkWidget *ok = gtk_image_new_from_icon_name("object-select-symbolic");
                gtk_widget_add_css_class(ok, "success");
                adw_action_row_add_suffix(ADW_ACTION_ROW(row), ok);
            } else if (jbool(s, "canSignIn")) {
                GtkWidget *b = button("Log in", {}, (std::string("wizard-login-") + id).c_str(), [i = std::string(id)] { openServiceSignIn(i); });
                gtk_widget_set_valign(b, GTK_ALIGN_CENTER);
                adw_action_row_add_suffix(ADW_ACTION_ROW(row), b);
            }
            rows.push_back(row);
        }
    });
}

bool anyStreamingService()
{
    for (const char *id : {"tidal", "qobuz", "kkbox", "nugs"})
        if (jbool(serviceRow(id), "signedIn"))
            return true;
    return false;
}

} // namespace loom::gtk
