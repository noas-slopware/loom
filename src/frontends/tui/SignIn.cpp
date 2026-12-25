// The first run and signing in, over the props `onboarding` and `signIn`: the Roon account and its license (login.broo win_login,
// win_nolicense), the setup steps (win_wizard_folders / _streaming / _audio) as one page that follows loomd's step, and the page of
// one service (settings.broo's account dialogs): the browser for TIDAL, KKBOX and nugs, a name and password for Qobuz, a user token
// for ListenBrainz, a code from Dropbox.
#include "App.h"

#include "base/Strings.h"
#include "base/System.h"

#include <algorithm>
#include <memory>

namespace loom::tui {

using base::jbool;
using base::jget;
using base::jstr;
using client2::sanitize;

namespace {
std::string s(const Json &j, const char *k) { return sanitize(jstr(j, k)); }
const char *const kStreaming[] = {"tidal", "qobuz", "kkbox", "nugs"};
}

void App::onboardingChanged()
{
    const bool due = !arcMode() && !jstr(m_store.prop("onboarding"), "step").empty();
    if (due && !m_setup) {
        closePanels();
        m_menu.clear();
        openOnboarding();
    } else if (!due && m_setup) {
        m_setup = false;
        closePanels();
    }
}

// The address the browser needs: this terminal may be on another machine than the browser.
void App::addSignInAddress(std::vector<PRow> &rows, const std::string &url)
{
    if (url.empty())
        return;
    rows.push_back(pText("Open this address in a browser:", true));
    const size_t w = size_t(std::max(20, m_screen.cols() - 8));   // an address has no spaces to wrap at
    for (size_t i = 0; i < url.size(); i += w)
        rows.push_back(pText(sanitize(url.substr(i, w))));
    rows.push_back(pItem("Open browser", "", [this, url] {
        if (!base::spawnDetached("/bin/sh", {"-c", "exec xdg-open \"$1\" >/dev/null 2>&1", "sh", url}))
            showMessage("Couldn't open a browser. Copy the address instead.");
    }));
    rows.push_back(pItem("Copy the address", "", [this, url] {
        copyText(url);
        showMessage("Address copied.", 2500);
    }));
}

void App::openOnboarding()
{
    m_setup = true;
    m_ipc.call("coreLoad");
    pushPanel("Set up Roon", [this](std::vector<PRow> &rows) {
        const Json &ob = m_store.prop("onboarding");
        const std::string step = jstr(ob, "step");
        if (step == "login")
            addAccountLogin(rows, jget(ob, "login"));
        else if (step == "license")
            addLicense(rows, jget(ob, "license"));
        else
            addSetupStep(rows, step);
    }, "Enter: choose   q: quit", nullptr, [this](const InputEvent &e, Panel &) {
        switch (e.key) {
        case KeyDown: case KeyUp: case 'j': case 'k': case 'g': case 'G': case KeyHome: case KeyEnd: case KeyPageDown: case KeyPageUp: case KeyEnter:
            return false;
        case 'q':
            m_quit = true;
            m_loop.quit(0);
            return true;
        default:
            return true;
        }
    });
}

void App::addAccountLogin(std::vector<PRow> &rows, const Json &login)
{
    const std::string state = jstr(login, "state");
    rows.push_back(pHead("Log in to Roon"));
    if (state == "waiting") {
        addWrapped(rows, "Finish logging in in your browser. Loom continues by itself.");
        addSignInAddress(rows, jstr(login, "url"));
        rows.push_back(pItem("The browser is done, but nothing happens…", "", [this] {
            openPrompt("The address the browser stopped at (roon://login?code=…)", "", [this](const std::string &u) {
                if (!base::trimmed(u).empty())
                    m_ipc.call("accountSignInCode", Json{{"url", base::trimmed(u)}});
            });
        }));
        rows.push_back(pItem("Cancel", "", [this] { m_ipc.call("accountSignInCancel"); }));
    } else if (state == "starting" || state == "checking") {
        rows.push_back(pText(state == "checking" ? "Logging in…" : "Getting the address…", true));
    } else {
        addWrapped(rows, jstr(login, "text") + " If you already have a Roon account, log in now.", true);
        if (!jstr(login, "error").empty()) {
            addWrapped(rows, jstr(login, "error"));
            rows.back().err = true;
        }
        if (login.contains("supported") && !jbool(login, "supported"))
            addWrapped(rows, "This Roon Server is too old for signing in from Loom. Update it first.");
        else
            rows.push_back(pItem("Log in", "", [this] { m_ipc.call("accountSignIn"); }));
    }
    rows.push_back(pText(""));
    rows.push_back(pItem("Restore a backup", "", [this] { openSettingsBackups(); }));
    rows.push_back(pItem("Select a different Roon Server", "", [this] { openCores(); }));
}

void App::addLicense(std::vector<PRow> &rows, const Json &lic)
{
    const bool busy = jbool(lic, "busy");
    rows.push_back(pHead(s(lic, "title")));
    addWrapped(rows, jstr(lic, "text"), true);
    if (!jstr(lic, "error").empty()) {
        addWrapped(rows, jstr(lic, "error"));
        rows.back().err = true;
    }
    if (busy)
        rows.push_back(pText("Checking…", true));
    if (jstr(lic, "kind") == "move") {
        const std::string server = s(lic, "server").empty() ? "Roon Server" : s(lic, "server");
        rows.push_back(pText("Your new server: " + server));
        for (const auto &m : jget(lic, "machines")) {
            const std::string id = jstr(m, "id"), name = s(m, "name");
            rows.push_back(pItem("Disconnect " + name, "Currently connected", [this, id, name, server] {
                confirm("Switch to " + server + " and disconnect " + name + "? Your music and settings are safe. (y/n)", [this, id] { m_ipc.call("accountUseMachine", Json{{"id", id}}); });
            }));
            rows.back().enabled = !busy;
        }
    }
    rows.push_back(pItem("Retry", "", [this] { m_ipc.call("accountRetry"); }));
    rows.back().enabled = !busy;
    rows.push_back(pItem("Not right now", "", [this] { m_ipc.call("accountLater"); }));
    rows.push_back(pText(""));
    rows.push_back(pItem("Log out", "", [this] { m_ipc.call("accountSignOut"); }));
    rows.push_back(pItem("Select a different Roon Server", "", [this] { openCores(); }));
}

void App::addSetupStep(std::vector<PRow> &rows, const std::string &step)
{
    bool any = false;
    if (step == "folders") {
        rows.push_back(pHead("Add your music"));
        addWrapped(rows, "If you keep your music on a USB drive or NAS, add its folder in Storage. Your files won't be moved or modified in any way.", true);
        for (const auto &l : jget(m_store.prop("storage"), "locations"))
            rows.push_back(pText("  " + (s(l, "name").empty() ? s(l, "path") : s(l, "name")) + (jbool(l, "isEnabled") ? "" : "  (off)"), true));
        rows.push_back(pItem("Storage…", "", [this] { openSettingsStorage(); }));
    } else if (step == "services") {
        for (const auto &sv : m_store.prop("serviceLogins"))
            any = any || (jbool(sv, "signedIn") && std::find(std::begin(kStreaming), std::end(kStreaming), jstr(sv, "id")) != std::end(kStreaming));
        rows.push_back(pHead(any ? "Connect more services" : "Add a music service"));
        addWrapped(rows, "Expand your library with millions of lossless albums from the artists you love. Discover new favorites, and add them to your library with a single click.", true);
        for (const char *id : kStreaming)
            for (const auto &sv : m_store.prop("serviceLogins")) {
                if (jstr(sv, "id") != id || jstr(sv, "status") == "NotSupported")
                    continue;
                PRow r = pItem(s(sv, "name"), jbool(sv, "signedIn") ? "✓ " + s(sv, "username") : "Log in", [this, i = std::string(id)] { openServiceSignIn(i); });
                r.enabled = jbool(sv, "canSignIn");
                rows.push_back(r);
            }
        rows.push_back(pText("You can always add a music service later.", true));
    } else {
        rows.push_back(pHead("Set up your Audio devices"));
        addWrapped(rows, "Connect any supported Audio device to your local network or your Roon Server and they'll appear in Audio.", true);
        rows.push_back(pItem("Audio…", "", [this] { openAudioDevices(); }));
    }
    rows.push_back(pText(""));
    rows.push_back(pItem(step == "audio" ? "Finish" : step == "services" && !any ? "Skip For Now" : "Continue", "", [this] { m_ipc.call("onboardingNext"); }));
    if (step != "folders")
        rows.push_back(pItem("Go back", "", [this] { m_ipc.call("onboardingBack"); }));
    rows.push_back(pItem("Skip setup", "", [this] { m_ipc.call("onboardingSkip"); }));
}

// --- one service ---------------------------------------------------------------------------------------------------------

void App::openServiceSignIn(const std::string &id)
{
    std::string name, how, account;
    for (const auto &sv : m_store.prop("serviceLogins"))
        if (jstr(sv, "id") == id) {
            name = s(sv, "name");
            how = jstr(sv, "signInHow");
            account = jstr(sv, "username");
        }
    m_ipc.call("serviceSignInClear");
    auto user = std::make_shared<std::string>(account);
    auto state = std::make_shared<std::string>();
    pushPanel(name, [this, id, name, how, user, state](std::vector<PRow> &rows) {
        const Json &all = m_store.prop("signIn");
        static const Json none = Json::object();
        const Json &now = jstr(all, "id") == id ? all : none;
        *state = jstr(now, "state");
        if (*state == "done") {
            rows.push_back(pText("Successfully signed in."));
            rows.push_back(pItem("Done", "", [this] { popPanel(); }));
            return;
        }
        if (!jstr(now, "error").empty()) {
            addWrapped(rows, jstr(now, "error"));
            rows.back().err = true;
        }
        if (*state == "starting" || *state == "checking") {
            rows.push_back(pText("Logging in…", true));
            return;
        }
        auto secret = [this, id](const std::string &title, const char *key, Json args) {
            openPrompt(title, "", [this, key, args](const std::string &t) {
                if (t.empty())
                    return;
                Json a = args;
                a[key] = t;
                m_ipc.call("serviceLogin", a);
            }, std::string(key) != "code");
        };
        if (how == "password") {
            rows.push_back(pField("Email", sanitize(*user), [this, user] { openPrompt("Email", *user, [user](const std::string &t) { *user = base::trimmed(t); }); }));
            rows.push_back(pItem("Log in…", "", [this, id, user, name, secret] {
                if (user->empty())
                    showMessage("Enter your " + name + " email first.");
                else
                    secret("Password", "password", Json{{"id", id}, {"username", *user}});
            }));
        } else if (how == "token") {
            addWrapped(rows, "Get your user token from ListenBrainz.org > Settings > User Token.", true);
            rows.push_back(pItem("User Token…", "", [id, secret] { secret("User Token", "token", Json{{"id", id}}); }));
        } else if (*state == "waiting" || (how == "code" && !jstr(now, "url").empty())) {
            addWrapped(rows, how == "code" ? std::string("Allow Roon to use your Dropbox account in the browser, then enter the code Dropbox gives you.") : "Waiting for " + name + " login");
            addSignInAddress(rows, jstr(now, "url"));
            if (how == "code")
                rows.push_back(pItem("Authentication code…", "", [id, secret] { secret("Authentication code", "code", Json{{"id", id}}); }));
        } else {
            addWrapped(rows, "If you already have a " + name + " account, log in now.", true);
            rows.push_back(pItem(*state == "failed" ? "Retry" : "Log in", "", [this, id] { m_ipc.call("serviceSignIn", Json{{"id", id}}); }));
        }
    }, "Enter: choose   Esc: cancel", [this, state] { m_ipc.call(*state == "starting" || *state == "waiting" ? "serviceSignInCancel" : "serviceSignInClear"); });
}

} // namespace loom::tui
