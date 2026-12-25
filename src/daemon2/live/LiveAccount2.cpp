// LiveSource2: signing in and the first run (login.broo win_login, win_nolicense, win_wizard_folders / _streaming /
// _audio_devices; settings.broo dialog_setup_tidal / _kkbox / _nugs, win_editaccountinfo, win_listenbrainz_account_info,
// dialog_dropbox_auth_code). The Core does the sign-ins; loomd starts them, passes the browser's answer on and says in prop
// `onboarding` and prop `signIn` where things stand. Passwords, codes and tokens only pass through: never logged, never in a prop.
#include "HttpFetch2.h"
#include "LiveSource2.h"

#include "roon2/intern/AccountCalls.h"
#include "roon2/intern/Args.h"
#include "roon2/intern/Session.h"
#include "roon2/intern/Wire.h"

#include "base/IniSettings.h"
#include "base/Json.h"
#include "base/Log.h"
#include "base/Loop.h"
#include "base/Strings.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <format>
#include <map>
#include <set>
#include <thread>

namespace loom::daemon2 {

using namespace loom::intern2;
using loom::base::jbool;
using loom::base::jget;
using loom::base::Json;
using loom::base::jstr;

namespace {

// AccountStatus, MachineStatus, LoginStatus (Roon.Broker.Api).
enum Account { NoAccount, LoggedIn, AccountUnauthorized, AccountBanned, AccountExpired, PendingLogin };
enum Machine { Licensed, NeedsAccount, NeedsLicense, LicenseExpired, NeedsBump, Indeterminate, MachineUnauthorized, MachineBanned, MachineExpired,
               AccountIssue };
enum Login { NotSupported, Disabled, NoAccountConfigured, Attempting, Succeeded, Failed, InvalidSubscription, Suspended, AttemptExpired };

struct Service {
    const char *id, *type, *name;
    const char *how;   // browser | password | token | code | "" (Loom can't start it)
};
constexpr Service kServices[] = {
    {"tidal", "Tidal", "TIDAL", "browser"},       {"qobuz", "Qobuz", "Qobuz", "password"},
    {"kkbox", "KKBox", "KKBOX", "browser"},       {"nugs", "Nugs", "nugs", "browser"},
    {"listenbrainz", "", "ListenBrainz", "token"}, {"dropbox", "Dropbox", "Dropbox", "code"},
    // Roon signs in to Last.fm with its own application secret, which Loom doesn't have.
    {"lastfm", "", "Last.fm", ""},
};

const Service *serviceById(const std::string &id)
{
    for (const Service &s : kServices)
        if (id == s.id)
            return &s;
    return nullptr;
}

const char *kTimeout = "We couldn't verify your account in time.";

std::string language()
{
    for (const char *name : {"LC_ALL", "LC_MESSAGES", "LANG"})
        if (const char *v = std::getenv(name); v && *v) {
            const std::string l = std::string(v).substr(0, 2);
            return l.size() == 2 && l != "C." && l != "PO" ? l : "en";
        }
    return "en";
}

std::string percentDecode(const std::string &s)
{
    std::string out;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '%' && i + 2 < s.size() && std::isxdigit(static_cast<unsigned char>(s[i + 1])) && std::isxdigit(static_cast<unsigned char>(s[i + 2]))) {
            out += char(std::stoi(s.substr(i + 1, 2), nullptr, 16));
            i += 2;
        } else {
            out += s[i];
        }
    }
    return out;
}

std::string queryValue(const std::string &query, const std::string &key)
{
    for (size_t at = 0; at < query.size();) {
        const size_t end = std::min(query.find('&', at), query.size());
        const std::string part = query.substr(at, end - at);
        if (part.starts_with(key + "="))
            return percentDecode(part.substr(key.size() + 1));
        at = end + 1;
    }
    return {};
}

} // namespace

const RoonObject *LiveSource2::accounts() const
{
    if (!m_session || m_session->state() != Session::State::Ready)
        return nullptr;
    const ObjectGraph &g = m_session->graph();
    const RoonObject *broker = g.object(m_session->serviceOid("Broker"));
    const RoonObject *a = broker ? g.object(broker->ref("Accounts")) : nullptr;
    return a && a->loaded ? a : nullptr;
}

std::string LiveSource2::coreId() const
{
    const Json &v = m_state.props.get("coreId");
    return v.is_string() ? v.get<std::string>() : std::string();
}

std::string LiveSource2::onboardingKey() const { return "onboarding/done_" + coreId(); }

// prop `onboarding` {step: "" | "login" | "license" | "folders" | "services" | "audio", ...}: what stands between this server and
// music. "login" and "license" follow the account; the three wizard steps come only after a sign-in made here, or while the
// server has no music at all (no storage folder, no service), and once per server (Roon's RanWizard... registry flags).
void LiveSource2::publishOnboarding()
{
    const RoonObject *acc = accounts();
    if (!acc) {
        m_roon.props().set("onboarding", Json{{"step", ""}});
        return;
    }
    const ObjectGraph &g = m_session->graph();
    const int account = acc->field("AccountStatus").toInt(), machine = acc->field("MachineStatus").toInt();
    std::string step;
    Json out = Json::object();

    // The browser's code was turned down: PendingLogin went back without an account.
    if (account == PendingLogin) {
        m_sawPending = true;
    } else if (account != LoggedIn && m_sawPending) {
        m_sawPending = false;
        m_accountTimer.stop();
        m_accountState = "failed";
        m_accountError = "The sign-in didn't work. Please try again.";
    }
    if (account != LoggedIn) {
        step = "login";
        m_freshSignIn = true;   // the wizard follows
        m_profilesFollowed = false;
        m_licenseLater = false;
        const bool pending = account == PendingLogin || m_accountState == "checking";
        out["login"] = Json{
            {"state", pending ? "checking" : m_accountState.empty() ? "idle" : m_accountState},
            {"supported", acc->field("IsSSOSupported").toBool()},
            {"url", m_accountUrl},
            {"text", account == AccountBanned  ? "This account can't be used with Roon."
                     : account == NoAccount    ? "Your Roon Server isn't signed in to a Roon account yet."
                                               : "Your Roon Server has to sign in to its Roon account again."},
            {"error", m_accountError}};
    } else {
        m_sawPending = false;
        m_accountTimer.stop();
        m_accountState.clear();
        m_accountUrl.clear();
        m_accountError.clear();
        // Profiles come with the account: everything asked for without one is asked again.
        if (m_freshSignIn && !m_profilesFollowed && profileObjectOid()) {
            m_profilesFollowed = true;
            publishProfiles();
            restartLibrary();
            m_roon.refreshShelves();
        }
        // win_nolicense. Right after a sign-in the state is Indeterminate until the Core has asked (the next update brings it).
        const bool issue = machine == NeedsLicense || machine == LicenseExpired || machine == NeedsBump || machine == AccountIssue
                        || machine == Indeterminate;
        if (issue && !m_licenseLater) {
            step = "license";
            Json machines = Json::array();
            if (machine == NeedsBump)
                for (const Value &v : g.object(acc->ref("BumpMachines")) ? g.object(acc->ref("BumpMachines"))->items : ValueList()) {
                    const RoonObject *o = v.isRef() ? g.object(v.refOid()) : nullptr;
                    const ValueMap m = o ? ValueMap() : v.toMap();
                    auto s = [&](const char *f) {
                        const auto it = m.find(f);
                        return o ? o->str(f) : it == m.end() ? std::string() : it->second.toString();
                    };
                    machines.push_back(Json{{"id", s("MachineId")}, {"name", s("MachineName")}});
                }
            out["license"] = Json{
                {"kind", machine == NeedsLicense ? "none" : machine == LicenseExpired ? "expired" : machine == NeedsBump ? "move"
                         : machine == AccountIssue ? "issue" : "offline"},
                {"title", machine == NeedsLicense     ? "No subscription"
                          : machine == LicenseExpired ? "Subscription expired"
                          : machine == NeedsBump      ? "Ready to switch?"
                          : machine == AccountIssue   ? "Account issue"
                                                      : "Are you online?"},
                {"text", machine == NeedsLicense     ? "This Roon account has no active subscription."
                         : machine == LicenseExpired ? "It looks like your subscription has expired or is no longer active."
                         : machine == NeedsBump      ? "You need to move your license to the new server below. Choose a device to disconnect. "
                                                       "Don't worry, your music and settings are safe."
                         : machine == AccountIssue   ? "There's a problem with your account, but it's probably something simple. "
                                                       "To resolve this, just visit the Accounts page on Roon's website."
                                                     : "Please check your internet connection and try again."},
                {"server", jstr(jget(m_roon.serverSettings(), "server"), "name")},
                {"machines", machines},
                {"busy", m_licenseBusy},
                {"error", m_licenseError}};
        } else if (!coreId().empty() && !loom::base::IniSettings(m_state.settingsFile()).contains(onboardingKey())) {
            const RoonObject *broker = g.object(m_session->serviceOid("Broker"));
            const RoonObject *locs = broker ? g.object(broker->ref("Locations")) : nullptr;
            if (!m_freshSignIn && m_wizardStep.empty() && locs && locs->loaded && g.object(locs->ref("Locations"))) {
                bool music = false;
                for (const RoonObject *l : g.resolveItems(g.object(locs->ref("Locations"))))
                    music = music || (l->field("Category").toInt() == 100 && l->field("IsEnabled").toBool());   // a watched folder in use
                for (const char *t : {"Tidal", "Qobuz", "KKBox", "Nugs"}) {
                    const RoonObject *s = g.first(t);
                    music = music || (s && s->field("LoginStatus").toInt() != NotSupported && s->field("LoginStatus").toInt() != NoAccountConfigured);
                }
                if (!music)
                    m_wizardStep = "folders";
            } else if (m_freshSignIn && m_wizardStep.empty()) {
                m_wizardStep = "folders";
            }
            step = m_wizardStep;
        }
    }
    out["step"] = step;
    m_roon.props().set("onboarding", out);
}

void LiveSource2::resetAccountState()
{
    m_accountState.clear();
    m_accountUrl.clear();
    m_accountError.clear();
    m_licenseBusy = m_licenseLater = m_freshSignIn = m_profilesFollowed = m_sawPending = false;
    m_accountTimer.stop();
    m_licenseError.clear();
    m_wizardStep.clear();
    m_signInConn.disconnect();
    m_signInFinisher = 0;   // the object went with its session
    ++m_signInSeq;
    m_signIn = Json::object();
    m_roon.props().set("signIn", m_signIn);
    m_roon.props().set("onboarding", Json{{"step", ""}});
}

void LiveSource2::setSignIn(const std::string &state, const std::string &error)
{
    m_signIn["state"] = state;
    m_signIn["error"] = error;
    if (state != "waiting")
        m_signIn.erase("url");
    m_roon.props().set("signIn", m_signIn);
}

// Where a sign-in stands, from the service's LoginStatus. m_signInFrom is what it was before: a status left over from an earlier
// try says nothing about this one. Accepted (OauthTransactionFinisher.Done "Success", Qobuz's own answer), the service still has to
// open its session, and an account without a plan is turned down only then.
void LiveSource2::followSignIn()
{
    const std::string state = jstr(m_signIn, "state");
    const Service *s = serviceById(jstr(m_signIn, "id"));
    const RoonObject *o = m_session && s && *s->type ? m_session->graph().first(s->type) : nullptr;
    if (!o || state.empty() || std::string(s->how) == "code")
        return;
    const int st = o->field("LoginStatus").toInt();
    if (st != m_signInFrom)
        m_signInFrom = -1;
    const bool browser = std::string(s->how) == "browser";
    const std::string noPlan = browser ? std::format("You need to have a paid account in order to use {} in Roon.", s->name)
                                       : std::format("This {} account isn't valid for use with Roon.", s->name);
    if (m_signInAccepted || (browser && state == "waiting" && m_signInFrom < 0)) {
        if (st == Succeeded && state != "done")
            endSignIn("done", {});
        else if (st == InvalidSubscription && jstr(m_signIn, "error") != noPlan)
            endSignIn("failed", noPlan);
        else if ((st == Failed || st == Suspended) && state != "failed")
            endSignIn("failed", std::format("There was an error authorizing with {}. Please try again.", s->name));
        else if (st == AttemptExpired && state != "failed")
            endSignIn("failed", kTimeout);
    }
}

void LiveSource2::endSignIn(const std::string &state, const std::string &error)
{
    m_signInConn.disconnect();
    if (m_signInFinisher && m_session)
        m_session->release(m_signInFinisher);
    m_signInFinisher = 0;
    ++m_signInSeq;
    setSignIn(state, error);
    m_coreSettingsTimer.start();
}

// Rows of prop `serviceLogins`: how each is signed in to and what can be done now.
void LiveSource2::decorateSignIns(Json &rows) const
{
    if (!m_session || !rows.is_array())
        return;
    for (Json &row : rows) {
        const Service *s = serviceById(jstr(row, "id"));
        if (!s)
            continue;
        const std::string st = jstr(row, "status");
        const bool none = st == "NoAccountConfigured", supported = st != "NotSupported";
        const bool streaming = std::string(s->how) == "browser" || std::string(s->how) == "password";
        row["signInHow"] = s->how;
        row["canSignIn"] = supported && *s->how && st != "LoginSucceeded" && st != "AttemptingLogin" && st != "Disabled";
        row["canSignOut"] = supported && !none;
        row["canRetry"] = st == "LoginFailed" || st == "AttemptExpired" || st == "InvalidSubscription" || st == "Suspended";
        row["canDisable"] = streaming && supported && !none;
        if (!*s->how && !jbool(row, "signedIn"))
            row["signInNote"] = "Last.fm can only be connected in Roon itself. Once it is, Loom's plays are scrobbled too.";
    }
}

bool LiveSource2::handleAccountCommand(const std::string &command, const Json &args)
{
    static const std::set<std::string> mine{"accountSignIn", "accountSignInCode", "accountSignInCancel", "accountSignOut", "accountRetry",
                                            "accountUseMachine", "accountRefresh", "accountLater", "onboardingNext", "onboardingBack", "onboardingSkip",
                                            "serviceSignIn", "serviceSignInCancel", "serviceSignInClear", "serviceLogin", "serviceSignOut",
                                            "serviceRetry", "serviceEnable"};
    if (!mine.contains(command))
        return false;
    const RoonObject *acc = accounts();
    if (!acc)
        return true;
    const ObjectGraph &g = m_session->graph();
    const auto alive = m_life.guard();
    auto quiet = [&](uint64_t target, const Call &c) { m_session->callNoReply(target, c.service, c.method, c.types, c.args); };

    if (command == "accountSignIn") {
        if (!acc->field("IsSSOSupported").toBool() || acc->field("AccountStatus").toInt() == LoggedIn)
            return true;
        m_accountState = "starting";
        m_accountError.clear();
        publishOnboarding();
        const Call c = calls::accountsLoginUrl();
        m_session->call(acc->oid, c.service, c.method, c.types, c.args, [this, alive](const CallResult &r) {
            if (!alive || !m_session || m_accountState != "starting")
                return;
            m_accountUrl = r.success ? BinaryReader(r.payload).string().value_or(std::string()) : std::string();
            const bool ok = m_accountUrl.starts_with("https://");
            m_accountState = ok ? "waiting" : "failed";
            if (!ok) {
                m_accountUrl.clear();
                m_accountError = "Your Roon Server couldn't start the sign-in. Check its internet connection and try again.";
            }
            publishOnboarding();
        }, 30000);
    } else if (command == "accountSignInCode") {
        // {url}: roon://login?code=..., from the browser through `loomd --open-url` or pasted; a bare code works too.
        const std::string text = loom::base::trimmed(jstr(args, "url"));
        const size_t q = text.find('?');
        const std::string code = q == std::string::npos ? (text.find("://") == std::string::npos ? text : std::string()) : queryValue(text.substr(q + 1), "code");
        if (acc->field("AccountStatus").toInt() == LoggedIn)
            return true;
        if (code.empty()) {
            m_accountError = "That address has no sign-in code in it. It starts with roon://login?code=";
            publishOnboarding();
            return true;
        }
        m_accountState = "checking";
        m_accountError.clear();
        m_accountUrl.clear();
        quiet(acc->oid, calls::accountsLoginConfirm(code));
        publishOnboarding();
        // LoginSSOConfirm has no answer of its own: AccountStatus becomes LoggedIn, or goes back from PendingLogin.
        m_accountTimer.setSingleShot(true);
        m_accountTimer.setCallback([this] {
            if (m_accountState != "checking")
                return;
            m_accountState = "failed";
            m_accountError = "The sign-in didn't work. Please try again.";
            publishOnboarding();
        });
        m_accountTimer.start(30000);
    } else if (command == "accountSignInCancel") {
        m_accountState.clear();
        m_accountUrl.clear();
        m_accountError.clear();
        publishOnboarding();
    } else if (command == "accountSignOut") {
        quiet(acc->oid, calls::accountsLogout());
    } else if (command == "accountRefresh") {   // roon://refreshaccount: something changed on Roon's account page
        const Call c = calls::accountsRefreshAccountData();
        m_session->call(acc->oid, c.service, c.method, c.types, c.args, [](const CallResult &) {}, 60000);
    } else if (command == "accountRetry" || command == "accountUseMachine") {
        const Call c = command == "accountRetry" ? calls::accountsRefreshMachineStatus() : calls::accountsBumpMachine(jstr(args, "id"));
        m_licenseBusy = true;
        m_licenseError.clear();
        publishOnboarding();
        m_session->call(acc->oid, c.service, c.method, c.types, c.args, [this, alive](const CallResult &r) {
            if (!alive)
                return;
            m_licenseBusy = false;
            if (!r.success)
                m_licenseError = std::format("That didn't work ({}). Please try again.", r.status);
            publishOnboarding();
        }, 60000);
    } else if (command == "accountLater") {
        m_licenseLater = true;
        publishOnboarding();
    } else if (command == "onboardingNext" || command == "onboardingBack" || command == "onboardingSkip") {
        static const std::vector<std::string> steps{"folders", "services", "audio"};
        const auto at = std::ranges::find(steps, m_wizardStep);
        if (at == steps.end())
            return true;
        if (command == "onboardingBack") {
            if (at != steps.begin())
                m_wizardStep = *std::prev(at);
        } else if (command == "onboardingSkip" || std::next(at) == steps.end()) {
            m_wizardStep.clear();
            m_freshSignIn = false;
            loom::base::IniSettings(m_state.settingsFile()).setValue(onboardingKey(), "true");
        } else {
            m_wizardStep = *std::next(at);
        }
        publishOnboarding();
    } else {
        const Service *s = serviceById(jstr(args, "id"));
        if (command == "serviceSignInClear") {
            if (jstr(m_signIn, "state") != "waiting" && jstr(m_signIn, "state") != "checking") {
                m_signIn = Json::object();
                m_roon.props().set("signIn", m_signIn);
            }
            return true;
        }
        if (command == "serviceSignInCancel")
            s = serviceById(jstr(m_signIn, "id"));
        if (!s)
            return true;
        const std::string how = s->how;
        const bool scrobbler = !*s->type;
        const RoonObject *o = scrobbler ? g.object(profileObjectOid()) : g.first(s->type);
        if (!o)
            return true;
        const uint64_t oid = o->oid;
        const int status = scrobbler ? o->field(std::string(s->id) == "lastfm" ? "LastFmLoginStatus" : "ListenBrainzLoginStatus").toInt()
                                     : o->field("LoginStatus").toInt();
        const std::string name = s->name;
        auto send = [&](const Call &c, const std::string &failed) {
            if (!c.reply) {
                quiet(oid, c);
                return;
            }
            m_session->call(oid, c.service, c.method, c.types, c.args, [this, alive, failed](const CallResult &r) {
                if (!alive)
                    return;
                if (!r.success)
                    m_roon.notify(failed + " (" + r.status + ").");
                m_coreSettingsTimer.start();
            }, 60000);
        };
        auto begin = [&](const char *state) {
            if (m_signInFinisher)
                m_session->release(std::exchange(m_signInFinisher, uint64_t(0)));
            m_signInConn.disconnect();
            m_signInAccepted = false;
            m_signInFrom = status;
            m_signIn = Json{{"id", s->id}, {"name", name}, {"how", how}, {"state", state}, {"error", ""}};
            m_roon.props().set("signIn", m_signIn);
            return ++m_signInSeq;
        };
        if (command == "serviceSignIn" && (how == "browser" || how == "code")) {
            // The Core gives the address; the frontend opens it. TIDAL, KKBOX and nugs then finish by themselves, Dropbox shows a
            // code that comes back with serviceLogin.
            if (status == Succeeded)
                return true;
            const int seq = begin("starting");
            const Call c = how == "code" ? calls::dropboxAuthenticationUrl() : calls::serviceStartOauth(s->type, language());
            m_session->call(oid, c.service, c.method, c.types, c.args, [this, alive, seq, how, name](const CallResult &r) {
                if (!alive || !m_session || seq != m_signInSeq)
                    return;
                std::string url;
                if (r.success && how == "code") {
                    url = BinaryReader(r.payload).string().value_or(std::string());
                } else if (const Value v = r.success ? m_session->graph().decodeReturnValue(r.payload) : Value(); v.isRef()) {
                    m_signInFinisher = v.refOid();
                    m_session->retain(m_signInFinisher);
                    if (const RoonObject *f = m_session->graph().object(m_signInFinisher))
                        url = f->str("LoginUrl");
                    // OauthTransactionFinisher.Done(OauthTransactionFinisher, string): "Success", else why not.
                    m_signInConn = m_session->graph().eventReceived.scoped([this, name](uint64_t from, const std::string &event, const Bytes &a) {
                        if (from != m_signInFinisher || !event.ends_with("::Done"))
                            return;
                        BinaryReader rd(a);
                        rd.flexLong();
                        const std::string result = rd.string().value_or(std::string());
                        if (result.empty() || result == "Success") {
                            m_signInAccepted = true;
                            setSignIn("checking", {});
                            followSignIn();
                        } else
                            endSignIn("failed", result == "TimedOut" || result == "NetworkTimeout"
                                                    ? std::string(kTimeout)
                                                    : std::format("There was an error authorizing with {}. Please try again.", name));
                    });
                }
                if (!url.starts_with("https://")) {
                    endSignIn("failed", std::format("There was an error authorizing with {}. Please try again.", name));
                    return;
                }
                m_signIn["url"] = url;
                setSignIn("waiting", {});
                followSignIn();
            }, 60000);
        } else if (command == "serviceSignInCancel") {
            const std::string state = jstr(m_signIn, "state");
            if (how == "browser" && (state == "starting" || state == "waiting"))
                quiet(oid, calls::serviceClearLogin(s->type));   // as Roon's Cancel
            endSignIn("", {});
            m_signIn = Json::object();
            m_roon.props().set("signIn", m_signIn);
        } else if (command == "serviceLogin" && how == "password") {
            const std::string user = loom::base::trimmed(jstr(args, "username")), password = jstr(args, "password");
            const int seq = begin("checking");
            if (user.empty() || password.empty()) {
                setSignIn("failed", user.empty() ? "Please enter your email address." : "Please enter your password.");
                return true;
            }
            const Call c = calls::qobuzLogin(user, password);
            m_session->call(oid, c.service, c.method, c.types, c.args, [this, alive, seq, name](const CallResult &r) {
                if (!alive || seq != m_signInSeq)
                    return;
                if (r.success) {
                    m_signInAccepted = true;
                    followSignIn();
                } else if (r.status == "InvalidUsername" || r.status == "InvalidPassword" || r.status == "Unauthorized" || r.status == "NotAuthorized")
                    endSignIn("failed", "Bad user name or password.");
                else
                    endSignIn("failed", std::format("Couldn't sign in to {} ({}).", name, r.status));
            }, 60000);
        } else if (command == "serviceLogin" && how == "code") {
            const std::string code = loom::base::trimmed(jstr(args, "code"));
            const int seq = begin("checking");
            if (code.empty()) {
                setSignIn("failed", "Paste the code Dropbox gave you.");
                return true;
            }
            const Call c = calls::dropboxAuthenticate(code);
            m_session->call(oid, c.service, c.method, c.types, c.args, [this, alive, seq](const CallResult &r) {
                if (alive && seq == m_signInSeq)
                    endSignIn(r.success ? "done" : "failed", r.success ? std::string() : "Dropbox didn't accept that code. Please get a new one.");
            }, 60000);
        } else if (command == "serviceLogin" && how == "token") {
            // ListenBrainz: Roon's client asks the site whether the token is good, then puts it on the profile.
            const std::string token = loom::base::trimmed(jstr(args, "token"));
            const int seq = begin("checking");
            if (token.empty() || token.find_first_of("\r\n") != std::string::npos) {
                setSignIn("failed", "Please enter your user token.");
                return true;
            }
            loom::base::Loop *loop = &m_loop;
            std::thread([this, alive, seq, token, oid, loop, name] {
                const auto r = net::httpFetch("GET", std::string("https://api.listenbrainz.org/1/validate-token"), {{"Authorization", "Token " + token}}, {}, 20000);
                const bool good = r && r->status == 200 && jbool(loom::base::parseJson(r->body), "valid");
                loop->post([this, alive, seq, token, oid, good, reached = r.has_value(), name] {
                    if (!alive || !m_session || seq != m_signInSeq)
                        return;
                    if (!good) {
                        endSignIn("failed", reached ? "Failed to connect to ListenBrainz. Please check your user token."
                                                    : "ListenBrainz can't be reached. Check your internet connection.");
                        return;
                    }
                    const Call c = calls::profileSetScrobbler(m_session->remoting(), true, token);
                    m_session->call(oid, c.service, c.method, c.types, c.args, [this, alive, seq, name](const CallResult &res) {
                        if (alive && seq == m_signInSeq)
                            endSignIn(res.success ? "done" : "failed", res.success ? std::string() : std::format("Couldn't sign in to {} ({}).", name, res.status));
                    }, 30000);
                });
            }).detach();
        } else if (command == "serviceSignOut") {
            if (scrobbler)
                send(calls::profileSetScrobbler(m_session->remoting(), std::string(s->id) == "listenbrainz", {}), "Roon couldn't disconnect " + name);
            else
                send(how == "code" ? calls::dropboxClear() : calls::serviceClearLogin(s->type), {});
        } else if (command == "serviceRetry") {
            send(scrobbler ? calls::profileRetryScrobbler(std::string(s->id) == "listenbrainz")
                 : how == "code" ? calls::dropboxRetry() : calls::serviceRetryLogin(s->type),
                 "Couldn't reconnect to " + name);
        } else if (command == "serviceEnable" && (how == "browser" || how == "password")) {
            send(calls::serviceSetDisabled(s->type, !jbool(args, "on")), "Roon couldn't change " + name);
        }
    }
    return true;
}

} // namespace loom::daemon2
