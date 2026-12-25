// The Roon account and the services from the command line: `core account`, `core login` / `logout`, `core service-login` / `-logout`.
// A password, token or code is read from the terminal without echo, or from stdin when that is not a terminal; never from the
// command line, where every user of the machine can read it.
#include "Ext.h"

#include "base/Strings.h"

#include <iostream>
#include <termios.h>
#include <unistd.h>

namespace loom::cli {

using base::jbool;
using base::jget;
using base::jstr;

namespace {

std::string readLine(const std::string &question, bool hidden)
{
    const bool tty = isatty(STDIN_FILENO);
    termios was{};
    if (tty) {
        std::cerr << question << ": " << std::flush;
        if (hidden && tcgetattr(STDIN_FILENO, &was) == 0) {
            termios off = was;
            off.c_lflag &= ~tcflag_t(ECHO);
            tcsetattr(STDIN_FILENO, TCSAFLUSH, &off);
        }
    }
    std::string line;
    std::getline(std::cin, line);
    if (tty && hidden) {
        tcsetattr(STDIN_FILENO, TCSAFLUSH, &was);
        std::cerr << "\n";
    }
    return base::trimmed(line);
}

const Json *service(App &a, const std::string &id)
{
    for (const auto &s : a.store.prop("serviceLogins"))
        if (jstr(s, "id") == id)
            return &s;
    return nullptr;
}

void withService(App &a, const std::string &id, std::function<void(const Json &)> fn)
{
    a.ipc.call("coreLoad");
    waitPropNow(a, "serviceLogins", [&a, id] { return service(a, id) != nullptr; }, 5000, [&a, id, fn](bool ok) {
        if (ok)
            fn(*service(a, id));
        else
            a.fail(Failed, "No service \"" + id + "\" on this Roon Server. `loom core services` lists them.");
    });
}

std::string login(App &a, const char *key) { return jstr(jget(a.store.prop("onboarding"), "login"), key); }
std::string signIn(App &a, const char *key) { return jstr(a.store.prop("signIn"), key); }

void accountShow(ExtCtx &c)
{
    App &a = c.a;
    a.ipc.call("coreLoad");
    waitPropNow(a, "serverSettings", [&a] { return jget(a.store.prop("serverSettings"), "account").is_object(); }, 5000, [&a](bool) {
        const Json &acc = jget(a.store.prop("serverSettings"), "account");
        const Json &lic = jget(a.store.prop("onboarding"), "license");
        if (a.o.json) {
            a.printJson(Json{{"account", acc}, {"onboarding", a.store.prop("onboarding")}});
            a.done(0);
            return;
        }
        a.out(jstr(acc, "status") == "LoggedIn" ? "Signed in as " + client2::sanitize(jstr(acc, "email")) : "Not signed in. `loom core login` signs in.");
        if (!jstr(lic, "title").empty())
            a.out(client2::sanitize(jstr(lic, "title")) + ": " + client2::sanitize(jstr(lic, "text")));
        a.done(0);
    });
}

void accountLogin(ExtCtx &c)
{
    App &a = c.a;
    if (jstr(a.store.prop("onboarding"), "step") != "login")
        return a.fail(Failed, "This Roon Server is signed in already. `loom core account` shows the account.");
    a.ipc.call("accountSignIn");
    waitProp(a, "onboarding", [&a] { const std::string st = login(a, "state"); return st == "waiting" || st == "failed"; }, 20000, [&a](bool ok) {
        if (!ok || login(a, "state") == "failed")
            return a.fail(Failed, login(a, "error").empty() ? "The Roon Server didn't answer." : login(a, "error"));
        a.out("Open this address in a browser and log in:");
        a.out(client2::sanitize(login(a, "url")));
        waitPropNow(a, "onboarding", [&a] { return jstr(a.store.prop("onboarding"), "step") != "login" || login(a, "state") == "failed"; }, 300000, [&a](bool in) {
            if (in && login(a, "state") != "failed")
                return finishWith(a, true, "Signed in.");
            a.fail(Failed, login(a, "error").empty() ? "Nobody logged in within five minutes." : login(a, "error"));
        });
    });
}

void waitSignIn(App &a, int ms)
{
    waitPropNow(a, "signIn", [&a] { const std::string st = signIn(a, "state"); return st == "done" || st == "failed"; }, ms, [&a](bool ok) {
        const bool in = ok && signIn(a, "state") == "done";
        finishWith(a, in, in ? "Successfully signed in." : signIn(a, "error").empty() ? "No answer." : signIn(a, "error"));
    });
}

void serviceLoginRun(ExtCtx &c)
{
    App &a = c.a;
    const std::string id = c.pos[0], user = c.pos.size() > 1 ? c.pos[1] : "";
    withService(a, id, [&a, id, user](const Json &row) {
        const std::string how = jstr(row, "signInHow"), name = client2::sanitize(jstr(row, "name"));
        if (how.empty())
            return a.fail(Failed, jstr(row, "signInNote").empty() ? name + " can't be signed in from Loom." : jstr(row, "signInNote"));
        if (!jbool(row, "canSignIn"))
            return a.fail(Failed, name + " is signed in already. Log it out first: loom core service-logout " + id);
        if (how == "password" || how == "token") {
            Json args{{"id", id}};
            if (how == "password")
                args["username"] = user.empty() ? readLine(name + " email", false) : user;
            args[how == "password" ? "password" : "token"] = readLine(how == "password" ? "Password" : "User Token", true);
            a.ipc.call("serviceLogin", args);
            waitProp(a, "signIn", [] { return true; }, 5000, [&a](bool) { waitSignIn(a, 60000); });
            return;
        }
        a.ipc.call("serviceSignIn", Json{{"id", id}});
        waitProp(a, "signIn", [&a] { const std::string st = signIn(a, "state"); return st == "waiting" || st == "failed" || st == "done"; }, 20000, [&a, id, how](bool ok) {
            if (!ok || signIn(a, "state") != "waiting")
                return waitSignIn(a, 0);
            a.out("Open this address in a browser and log in:");
            a.out(client2::sanitize(signIn(a, "url")));
            if (how == "code") {
                a.ipc.call("serviceLogin", Json{{"id", id}, {"code", readLine("Authentication code", false)}});
                waitProp(a, "signIn", [] { return true; }, 5000, [&a](bool) { waitSignIn(a, 60000); });
            } else {
                waitSignIn(a, 300000);
            }
        });
    });
}

void serviceCall(ExtCtx &c, const char *method, const char *can, const std::string &cannot, const std::string &done)
{
    App &a = c.a;
    withService(a, c.pos[0], [&a, id = c.pos[0], method, can, cannot, done](const Json &row) {
        if (!jbool(row, can))
            return a.fail(Failed, client2::sanitize(jstr(row, "name")) + " " + cannot);
        a.ipc.call(method, Json{{"id", id}});
        finishSent(a, done);
    });
}

void serviceLogout(ExtCtx &c) { serviceCall(c, "serviceSignOut", "canSignOut", "isn't signed in.", "Logged out."); }
void serviceRetry(ExtCtx &c) { serviceCall(c, "serviceRetry", "canRetry", "has nothing to retry.", "Trying again."); }

void serviceEnable(ExtCtx &c)
{
    bool on = false;
    App &a = c.a;
    if (!parseSwitch(c.pos[1], &on))
        return a.fail(Usage, "Use on or off.");
    withService(a, c.pos[0], [&a, id = c.pos[0], on](const Json &row) {
        if (!jbool(row, "canDisable"))
            return a.fail(Failed, client2::sanitize(jstr(row, "name")) + " has no account to turn on or off.");
        a.ipc.call("serviceEnable", Json{{"id", id}, {"on", on}});
        finishSent(a, on ? "Enabled." : "Disabled.");
    });
}

} // namespace

void extAccount(std::vector<ExtVerb> &out)
{
    static const ExtVerb table[] = {
        {"core", "account", "", "Show the Roon account the server is signed in to, and what is wrong with its license.", "ST-05", 0, accountShow},
        {"core", "login", "", "Sign the Roon Server in to a Roon account: prints the address to open in a browser and waits for it.", "SH-65", 0, accountLogin},
        {"core", "service-login", "ID [EMAIL]", "Sign in to tidal, qobuz, kkbox, nugs, dropbox or listenbrainz. A password, token or code is asked for, or read from stdin.", "ST-71", 1, serviceLoginRun},
        {"core", "service-logout", "ID", "Log out of a service.", "ST-71", 1, serviceLogout},
        {"core", "service-retry", "ID", "Try a failed login of a service again.", "ST-71", 1, serviceRetry},
        {"core", "service-enable", "ID on|off", "Turn a service on or off without logging out.", "ST-71", 2, serviceEnable},
    };
    for (const ExtVerb &v : table)
        out.push_back(v);
}

} // namespace loom::cli
