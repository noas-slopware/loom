#include "Session.h"

#include "Library.h"

#include "base/Log.h"
#include "base/System.h"

#include <linux/netlink.h>
#include <linux/rtnetlink.h>
#include <sys/epoll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <ctime>
#include <deque>
#include <map>
#include <set>
#include <utility>

namespace arc {

using namespace loom::base;

struct Session::PageRun {
    std::string route;
    Json body;
    CoreConnection::PageHandlers h;
    uint64_t httpId = 0;
    bool gotFragment = false;
    bool retried = false;
    bool cancelled = false;
    // Fragments that wait for artists' names (deliverPage), and the end of the page behind them.
    std::deque<PageFragment> waiting;
    std::set<std::string> asked;
    bool lookingUp = false;
    bool delivering = false;
    std::function<void()> finish;
};

namespace {
// The languages of a request whose reply has names in it: ARC's browseSettings.
std::vector<std::string> nameLanguages(const Json &body)
{
    std::vector<std::string> out;
    for (const Json &l : jget(jget(body, "browseSettings"), "localizationLanguages"))
        out.push_back(jstr(l));
    return out;
}
int64_t now() { return int64_t(std::time(nullptr)); }
int clampDelayMs(int64_t seconds)
{
    if (seconds < 1)
        seconds = 1;
    if (seconds > 6 * 3600)
        seconds = 6 * 3600;   // re-checked when it fires
    return int(seconds * 1000);
}
} // namespace

Session::Session(Config &config, Store &store, ipc::PropStore &props)
    : m_config(config), m_store(store), m_props(props), m_apk(config, store, props), m_cloud(config, store), m_core(config)
{
    m_cloud.setAppConstants(&m_apk);
    // The constants arriving (or failing) changes whether the app can sign in.
    m_apk.changed.connect(m_life, [this] {
        const Json s = m_props.get("session");
        if (s.is_object())
            setSessionState(jstr(s, "state"), jstr(s, "error"));
    });
    for (Timer *t : {&m_grantTimer, &m_keypairTimer, &m_retryTimer, &m_netTimer})
        t->setSingleShot(true);
    // Both renewals chase wall-time expiries, so they must count suspended time too.
    m_grantTimer.setClock(CLOCK_BOOTTIME);
    m_keypairTimer.setClock(CLOCK_BOOTTIME);
    m_forcedOffline = jbool(m_store.data(), "offlineMode");
    m_grantTimer.setCallback([this] {
        if (!m_cloud.loggedIn())
            return;
        if (m_forcedOffline)
            return;   // renewed when going online again (armRenewals)
        if (m_cloud.grantNeedsRenewal())
            m_cloud.grant([this](bool ok, const Json &r) {
                if (ok) {
                    m_grantRetryMs = 5000;
                    return armRenewals();
                }
                // Past its renewal time a failed grant would be retried every second: back off instead.
                logWarning("arcd: grant renewal: {}", jstr(r));
                m_grantTimer.start(m_grantRetryMs);
                m_grantRetryMs = std::min(m_grantRetryMs * 2, 300000);
            });
        else
            armRenewals();
    });
    m_keypairTimer.setCallback([this] {
        const auto &kp = m_core.keypair();
        if (kp.valid() && kp.validTo - now() > 600)
            return armRenewals();
        connect(true);
    });
    m_retryTimer.setCallback([this] { connect(); });
    m_netTimer.setCallback([this] {
        if (!m_core.coreId().empty() && m_cloud.loggedIn() && !m_forcedOffline) {
            logInfo("arcd: network changed, racing the Core endpoints again");
            connect();
        }
    });
}

Session::~Session()
{
    m_life.reset();
    m_netWatch.reset();
    if (m_netFd >= 0)
        ::close(m_netFd);
}

std::string Session::profileId() const { return jstr(m_store.data(), "profileId"); }

void Session::setSessionState(const std::string &state, const std::string &error)
{
    const auto &st = m_store.data();
    Json s = {{"state", state}, {"userId", jstr(st, "userId")}, {"email", jstr(st, "email")},
              {"arcZone", jstr(st, "arcZone")}, {"canLogin", m_apk.canLogin()},
              {"opensBrowser", m_config.openBrowser}};
    if (!error.empty())
        s["error"] = error;
    if (!m_apk.canLogin() && !m_apk.error().empty())
        s["constantsError"] = m_apk.error();
    const Json &ent = jget(st, "entitlement");
    if (ent.is_object())
        s["entitlementEnd"] = isoTime(jdouble(ent, "end"));
    m_props.set("session", s);
}

void Session::start()
{
    m_apk.start();
    publishOffline();
    m_props.set("loginUrl", "");
    m_props.set("cores", Json::array());
    m_props.set("coreId", jstr(m_store.data(), "coreId"));
    m_props.set("profiles", Json::array());
    m_props.set("profileId", profileId());
    publishConnection("idle");
    watchNetwork();
    if (!m_cloud.loggedIn()) {
        setSessionState("loggedOut");
        return;
    }
    setSessionState("loggedIn");
    armRenewals();
    publishCores();
    if (m_forcedOffline) {
        publishConnection("offline");
        return;   // nothing goes out until offline mode is switched off
    }
    const std::string coreId = jstr(m_store.data(), "coreId");
    if (!coreId.empty() && jget(m_store.data(), "cores").is_array())
        selectCore(coreId);
    else
        discover();
}

void Session::registerCalls(ipc::Server &server)
{
    m_apk.registerCalls(server);
    server.addCall("login", [this](const Json &, ipc::Reply reply) {
        if (!m_apk.canLogin())
            return reply(false, m_apk.error().empty() ? std::string("Loom ARC is still getting ready (downloading the app's keys)")
                                                      : m_apk.error());
        const std::string url = m_cloud.beginLogin();
        m_props.set("loginUrl", url);
        setSessionState("awaitingBrowser");
        if (m_config.openBrowser && !spawnDetached("xdg-open", {url}))
            logWarning("arcd: could not start xdg-open; the login URL is in the loginUrl prop");
        // opensBrowser: arcd ran xdg-open itself, so a frontend must not open the URL a second time.
        reply(true, Json {{"url", url}, {"opensBrowser", m_config.openBrowser}});
    });
    server.addCall("loginCallback", [this](const Json &args, ipc::Reply reply) { handleCallback(jstr(args, "url"), reply); });
    server.addCall("logout", [this](const Json &, ipc::Reply reply) { logout(reply); });
    server.addCall("discover", [this](const Json &, ipc::Reply reply) {
        discover([reply](bool ok) { reply(ok, ok ? Json::object() : Json("discover failed")); });
    });
    server.addCall("selectCore", [this](const Json &args, ipc::Reply reply) { selectCore(jstr(args, "coreId"), reply); });
    // ARC's "Disconnect from <Core>" (Settings, ABOUT): the Core is let go, the sign-in stays; the Core list shows again.
    server.addCall("disconnectCore", [this](const Json &, ipc::Reply reply) {
        m_core.cancelRace();
        auto pages = std::move(m_pages);
        m_pages.clear();
        for (auto &[h, run] : pages) {
            run->cancelled = true;
            if (run->httpId)
                m_core.cancel(run->httpId);
        }
        for (auto &[h, run] : pages)
            if (run->h.onDone)
                run->h.onDone(false, "cancelled", 0);
        m_readyWaiters.clear();
        m_keypairTimer.stop();
        m_retryTimer.stop();
        m_core.setCore({}, {});
        m_core.setKeypair({});
        setReady(false);
        m_store.data().erase("coreId");
        m_store.save();
        m_props.set("coreId", "");
        m_props.set("profiles", Json::array());
        m_props.set("profileId", "");
        publishConnection("idle");
        reply(true, Json::object());
    });
    server.addCall("reconnect", [this](const Json &, ipc::Reply reply) {
        connect();
        reply(true, Json::object());
    });
    // Settings, PROFILE, Offline mode (docs/arc-protocol.md 18.1).
    server.addCall("setOfflineMode", [this](const Json &a, ipc::Reply reply) {
        if (!jget(a, "on").is_boolean())
            return reply(false, "on is a boolean");
        setForcedOffline(jbool(a, "on"));
        reply(true, Json::object());
    });
}

bool Session::setProp(const std::string &name, const Json &value)
{
    if (name != "profileId" || !value.is_string())
        return false;
    const std::string id = value.get<std::string>();
    bool known = false;
    for (const auto &p : m_props.get("profiles"))
        known = known || jstr(p, "profileId") == id;
    if (!known)
        return false;
    m_store["profileId"] = id;
    m_store.save();
    m_props.set("profileId", id);
    profileChanged.emit();
    return true;
}

void Session::handleCallback(const std::string &url, ipc::Reply reply)
{
    setSessionState("loggingIn");
    m_cloud.finishLogin(url, [this, reply](bool ok, const Json &r) {
        if (!ok) {
            setSessionState("loggedOut", jstr(r));
            if (reply)
                reply(false, r);
            return;
        }
        m_props.set("loginUrl", "");
        afterLogin();
        if (reply)
            reply(true, Json::object());
    });
}

void Session::afterLogin()
{
    setSessionState("loggedIn");
    armRenewals();
    discover();
}

void Session::publishCores()
{
    Json out = Json::array();
    for (const auto &c : jget(m_store.data(), "cores")) {
        const Json &cd = jget(c, "clientData");
        out.push_back({{"coreId", jstr(c, "coreId")}, {"name", jstr(c, "name")}, {"displayVersion", jstr(c, "displayVersion")},
                       {"platform", jstr(c, "platform")}, {"accessStatus", jstr(cd, "accessStatus")},
                       {"accountStatus", jstr(cd, "accountStatus")}, {"machineStatus", jstr(cd, "machineStatus")},
                       {"loadStatus", jstr(cd, "loadStatus")}, {"updateStatus", jstr(cd, "updateStatus")},
                       {"localEndpoints", jget(c, "localEndpoints")}, {"publicEndpoints", jget(c, "publicEndpoints")}});
    }
    m_props.set("cores", out);
}

bool Session::offline() const { return m_forcedOffline || m_autoOffline; }

void Session::publishOffline()
{
    m_props.set("offline", {{"forced", m_forcedOffline}, {"active", offline()},
                            {"reason", m_forcedOffline ? Json("forced") : m_autoOffline ? Json("unreachable") : Json()}});
    // Calls waiting for the Core answer "offline" now instead of waiting as long as the network is gone.
    if (offline()) {
        auto w = std::move(m_callWaiters);
        m_callWaiters.clear();
        for (auto &c : w)
            c.second();
    }

}

void Session::setForcedOffline(bool on)
{
    if (on == m_forcedOffline)
        return;
    m_forcedOffline = on;
    m_store["offlineMode"] = on;
    m_store.save();
    if (on) {
        // Nothing goes to the Core or the cloud: no hello, no /sync, no presets, no OPRA.
        m_retryTimer.stop();
        m_core.cancelRace();
        m_connecting = false;
        if (m_ready)
            setReady(false);
        publishConnection("offline");
    } else if (m_cloud.loggedIn()) {
        armRenewals();
        m_retryDelayMs = 5000;
        if (!m_core.coreId().empty())
            connect();
        else
            discover();
    }
    publishOffline();
    offlineChanged.emit();
}

void Session::publishConnection(const std::string &state, const std::string &error)
{
    // Every endpoint failed /hello, or the keypair could not be had before the Core was ever reached (the network is
    // gone): offline [impl]. A retry ("connecting") keeps the state; only a connection (or none wanted) ends it.
    const bool autoOffline = state == "unreachable" || (state == "error" && !m_ready) || (state == "connecting" && m_autoOffline);
    if (autoOffline != m_autoOffline) {
        m_autoOffline = autoOffline;
        publishOffline();
        offlineChanged.emit();
    }
    Json c = {{"state", state}, {"endpoint", m_core.endpoint()}, {"keypairValidTo", m_core.keypair().validTo
                                                                      ? Json(isoTime(double(m_core.keypair().validTo)))
                                                                      : Json()}};
    if (!error.empty())
        c["error"] = error;
    m_props.set("connection", c);
}

void Session::discover(std::function<void(bool)> then)
{
    m_cloud.discover([this, then](bool ok, const Json &r) {
        if (!ok) {
            logWarning("arcd: discover: {}", jstr(r));
            publishConnection("error", jstr(r));
            if (then)
                then(false);
            return;
        }
        m_store["cores"] = r;
        m_store.save();
        publishCores();
        const std::string stored = jstr(m_store.data(), "coreId");
        std::string pick;
        for (const auto &c : r)
            if (jstr(c, "coreId") == stored)
                pick = stored;
        if (pick.empty() && r.size() == 1)
            pick = jstr(r[0], "coreId");
        if (!pick.empty())
            selectCore(pick);
        if (then)
            then(true);
    });
}

void Session::selectCore(const std::string &coreId, ipc::Reply reply)
{
    const Json *core = nullptr;
    for (const auto &c : jget(m_store.data(), "cores"))
        if (jstr(c, "coreId") == coreId)
            core = &c;
    if (!core) {
        if (reply)
            reply(false, "unknown core " + coreId);
        return;
    }
    const bool changed = coreId != m_core.coreId();
    if (changed && m_ready)
        setReady(false);
    std::vector<std::string> eps;
    for (const char *k : {"localEndpoints", "publicEndpoints", "endpoints"})
        for (const auto &e : jget(*core, k))
            if (e.is_string())
                eps.push_back(e.get<std::string>());
    m_core.setCore(coreId, eps);
    m_store["coreId"] = coreId;
    const Json &kps = jget(m_store.data(), "keypairs");
    const CoreKeypair kp = CoreKeypair::fromJson(jget(kps, coreId));
    if (kp.valid() && kp.coreId == coreId)
        m_core.setKeypair(kp);
    else
        m_core.setKeypair({});
    if (const std::string ep = jstr(jget(m_store.data(), "endpoints"), coreId); !ep.empty())
        m_core.setEndpoint(ep);
    m_store.save();
    m_props.set("coreId", coreId);
    connect();
    if (reply)
        reply(true, Json::object());
}

void Session::ensureKeypair(bool force, std::function<void(bool, const std::string &)> then)
{
    const auto &kp = m_core.keypair();
    if (!force && kp.valid() && kp.validTo - now() > 300)
        return then(true, {});
    const std::string coreId = m_core.coreId();
    m_cloud.keypair(coreId, [this, coreId, then](bool ok, const CoreKeypair &k, const std::string &err) {
        if (!ok)
            return then(false, err);
        if (coreId != m_core.coreId())
            return then(false, "core changed");
        m_core.setKeypair(k);
        m_store["keypairs"][coreId] = k.toJson();
        m_store.save();
        logInfo("arcd: keypair {} valid until {}", k.keypairId, isoTime(double(k.validTo)));
        armRenewals();
        then(true, {});
    });
}

void Session::connect(bool renewKeypairFirst)
{
    if (m_core.coreId().empty() || !m_cloud.loggedIn() || m_forcedOffline)
        return;
    if (m_connecting)
        return;
    m_connecting = true;
    m_retryTimer.stop();
    publishConnection("connecting");
    ensureKeypair(renewKeypairFirst, [this, renewKeypairFirst](bool ok, const std::string &err) {
        if (m_forcedOffline) {
            m_connecting = false;
            return;
        }
        if (!ok) {
            m_connecting = false;
            logWarning("arcd: keypair: {}", err);
            publishConnection("error", err);
            scheduleRetry();
            return;
        }
        m_core.race([this, renewKeypairFirst](bool ok2, const std::string &, const std::string &err2) {
            m_connecting = false;
            if (ok2)
                return onConnected();
            if (err2 == "keypair" && !renewKeypairFirst) {
                logInfo("arcd: the Core rejected the keypair, fetching a new one");
                return connect(true);
            }
            logWarning("arcd: no Core endpoint answered: {}", err2);
            if (m_ready)
                setReady(false);
            publishConnection("unreachable", err2);
            scheduleRetry();
        });
    });
}

void Session::scheduleRetry()
{
    m_retryTimer.start(m_retryDelayMs);
    m_retryDelayMs = std::min(m_retryDelayMs * 2, 300000);
}

void Session::onConnected()
{
    m_retryDelayMs = 5000;
    m_store["endpoints"][m_core.coreId()] = m_core.endpoint();
    m_store.save();
    publishConnection("connected");
    endpointChanged.emit();
    loadProfiles();
}

void Session::loadProfiles()
{
    m_core.call("/profiles", Json(), [this](CoreReply &r) {
        if (!r.ok()) {
            logWarning("arcd: /profiles: {} {}", r.status, r.error);
            publishConnection("error", "profiles: " + (r.error.empty() ? std::to_string(r.status) : r.error));
            scheduleRetry();
            return;
        }
        Json profiles = Json::array();
        for (const auto &p : jget(r.value, "profiles"))
            profiles.push_back({{"profileId", jstr(p, "profileId")}, {"name", jstr(p, "name")}, {"imageUrl", jget(p, "imageUrl")}});
        m_props.set("profiles", profiles);
        std::string pid = profileId();
        bool known = false;
        for (const auto &p : profiles)
            known = known || jstr(p, "profileId") == pid;
        if (!known && !profiles.empty()) {
            pid = jstr(profiles[0], "profileId");
            m_store["profileId"] = pid;
            m_store.save();
        }
        m_props.set("profileId", pid);
        setReady(!pid.empty());
    });
}

void Session::setReady(bool on)
{
    if (m_ready == on) {
        if (on) {
            auto calls = std::move(m_callWaiters);
            m_callWaiters.clear();
            for (auto &c : calls)
                c.first();
            auto w = std::move(m_readyWaiters);
            m_readyWaiters.clear();
            for (auto &fn : w)
                fn();
        }
        return;
    }
    m_ready = on;
    readyChanged.emit();
    if (on) {
        auto calls = std::move(m_callWaiters);
        m_callWaiters.clear();
        for (auto &c : calls)
            c.first();
        auto w = std::move(m_readyWaiters);
        m_readyWaiters.clear();
        for (auto &fn : w)
            fn();
    }
}

void Session::whenReady(std::function<void()> fn)
{
    if (m_ready)
        return fn();
    m_readyWaiters.push_back(std::move(fn));
    if (!m_connecting && !m_core.coreId().empty() && !m_forcedOffline)
        connect();
}

void Session::coreCall(const std::string &route, const Json &body, std::function<void(CoreReply &)> done, int timeoutMs)
{
    if (m_forcedOffline || (m_autoOffline && !m_ready)) {
        Loop::instance().invokeLater([done] {
            CoreReply r;
            r.error = "offline";
            done(r);
        }, m_life.guard());
        return;
    }
    auto attempt = std::make_shared<std::function<void(bool)>>();
    *attempt = [this, route, body, done, timeoutMs, attempt, g = m_life.guard()](bool retried) {
        if (!g)
            return;
        m_core.call(route, body, [this, body, done, retried, attempt, g](CoreReply &r) {
            if (!g)
                return;
            const bool keypairProblem = r.status == 500;
            const bool transport = !r.error.empty() && r.error != "refused" && r.status == 0;
            if (!retried && (keypairProblem || transport)) {
                logInfo("arcd: Core call failed ({}), reconnecting and retrying once", keypairProblem ? "500" : r.error);
                m_callWaiters.push_back({[attempt] { (*attempt)(true); }, [attempt, done] {
                    CoreReply off;
                    off.error = "offline";
                    done(off);
                    *attempt = nullptr;
                }});
                if (m_ready)
                    setReady(false);
                connect(keypairProblem);
                return;
            }
            *attempt = nullptr;   // break the cycle
            const std::vector<std::string> languages = nameLanguages(body);
            const std::set<std::string> ids = r.ok() && languages.size() > 1 ? m_names.unknown(r.value, languages) : std::set<std::string>();
            if (ids.empty()) {
                if (languages.size() > 1)
                    m_names.apply(r.value, languages);
                return done(r);
            }
            lookUpNames(ids, languages, [this, done, languages, reply = std::make_shared<CoreReply>(std::move(r))] {
                m_names.apply(reply->value, languages);
                done(*reply);
            });
        }, timeoutMs);
    };
    if (m_ready || !m_core.endpoint().empty()) {
        (*attempt)(false);
    } else {
        m_callWaiters.push_back({[attempt] { (*attempt)(false); }, [attempt, done] {
            CoreReply off;
            off.error = "offline";
            done(off);
            *attempt = nullptr;
        }});
        if (!m_connecting && !m_core.coreId().empty() && !m_forcedOffline)
            connect();
    }
}

uint64_t Session::corePage(const std::string &route, const Json &body, CoreConnection::PageHandlers h)
{
    if (m_forcedOffline) {
        const uint64_t handle = ++m_nextPage;
        Loop::instance().invokeLater([h] {
            if (h.onDone)
                h.onDone(false, "offline", 0);
        }, m_life.guard());
        return handle;
    }
    auto run = std::make_shared<PageRun>();
    run->route = route;
    run->body = body;
    run->h = std::move(h);
    const uint64_t handle = ++m_nextPage;
    m_pages[handle] = run;
    auto startRun = std::make_shared<std::function<void()>>();
    *startRun = [this, run, handle, startRun, g = m_life.guard()] {
        if (!g || run->cancelled)
            return;
        CoreConnection::PageHandlers ph;
        ph.onFragment = [this, run, handle, g](PageFragment &f) {
            run->gotFragment = true;
            if (!g || run->cancelled)
                return;
            run->waiting.push_back(std::move(f));
            deliverPage(handle, run);
        };
        ph.onDone = [this, run, handle, startRun, g](bool ok, const std::string &err, long status) {
            if (!g || run->cancelled)
                return;
            if (!ok && !run->gotFragment && !run->retried && (status == 500 || status == 0)) {
                run->retried = true;
                logInfo("arcd: page {} failed ({}), reconnecting and retrying once", run->route,
                        status == 500 ? "500" : err);
                m_readyWaiters.push_back([startRun] { (*startRun)(); });
                if (m_ready)
                    setReady(false);
                connect(status == 500);
                return;
            }
            run->finish = [done = run->h.onDone, ok, err, status] {
                if (done)
                    done(ok, err, status);
            };
            *startRun = nullptr;
            deliverPage(handle, run);
        };
        run->httpId = m_core.page(run->route, run->body, ph);
    };
    whenReady([startRun] {
        if (*startRun)
            (*startRun)();
    });
    return handle;
}

void Session::deliverPage(uint64_t handle, const std::shared_ptr<PageRun> &run)
{
    if (run->lookingUp || run->delivering)
        return;
    run->delivering = true;
    const std::vector<std::string> languages = nameLanguages(run->body);
    while (!run->cancelled && !run->waiting.empty()) {
        if (languages.size() > 1) {
            std::set<std::string> ids;
            for (const PageFragment &f : run->waiting)
                ids.merge(m_names.unknown(f.value, languages));
            std::erase_if(ids, [&run](const std::string &id) { return run->asked.contains(id); });
            if (!ids.empty() && !m_names.unknown(run->waiting.front().value, languages).empty()) {
                run->asked.insert(ids.begin(), ids.end());
                run->lookingUp = true;
                run->delivering = false;
                return lookUpNames(ids, languages, [this, handle, run] {
                    run->lookingUp = false;
                    deliverPage(handle, run);
                });
            }
        }
        PageFragment f = std::move(run->waiting.front());
        run->waiting.pop_front();
        if (languages.size() > 1)
            m_names.apply(f.value, languages);
        if (run->h.onFragment)
            run->h.onFragment(f);
    }
    run->delivering = false;
    if (run->cancelled || !run->finish)
        return;
    m_pages.erase(handle);
    const auto finish = std::exchange(run->finish, nullptr);
    finish();
}

void Session::lookUpNames(const std::set<std::string> &ids, const std::vector<std::string> &languages, std::function<void()> then)
{
    struct Run {
        std::map<std::string, ArtistNames::Names> names;
        size_t left = 0;
        bool ok = true;
    };
    auto run = std::make_shared<Run>();
    // One request with all of the languages (the artist's name everywhere), one with each alone.
    std::vector<std::vector<std::string>> asks = {languages};
    for (const std::string &l : languages)
        asks.push_back({l});
    run->left = asks.size();
    for (size_t i = 0; i < asks.size(); ++i) {
        Json settings = defaultBrowseSettings();
        settings["localizationLanguages"] = asks[i];
        CoreConnection::PageHandlers h;
        h.onFragment = [run, i](PageFragment &f) {
            const std::string name = jstr(f.value, "name");
            if (f.id.empty() || name.empty())
                return;
            if (i == 0)
                run->names[f.id].name = name;
            else
                run->names[f.id].others.insert(name);
        };
        h.onDone = [this, run, ids, languages, then, g = m_life.guard()](bool ok, const std::string &err, long status) {
            if (!g)
                return;
            if (!ok)
                logWarning("arcd: the names of {} artists did not load ({})", ids.size(), err.empty() ? std::to_string(status) : err);
            run->ok = run->ok && ok;
            if (--run->left > 0)
                return;
            if (run->ok)
                for (const std::string &id : ids)
                    m_names.learn(languages, id, run->names[id]);   // empty: the Core doesn't know it, not asked again
            then();
        };
        m_core.page("/metadata", {{"objectIds", ids}, {"browseSettings", settings}}, h);
    }
}

void Session::cancelPage(uint64_t handle)
{
    auto it = m_pages.find(handle);
    if (it == m_pages.end())
        return;
    auto run = it->second;
    run->cancelled = true;
    if (run->httpId)
        m_core.cancel(run->httpId);
    m_pages.erase(it);
    // The caller still gets its answer, so nothing waits for a page that will never finish.
    if (run->h.onDone)
        run->h.onDone(false, "cancelled", 0);
}

void Session::armRenewals()
{
    if (!m_cloud.loggedIn())
        return;
    if (const int64_t at = m_cloud.grantRenewAt(); at > 0)
        m_grantTimer.start(clampDelayMs(at - 600 - now()));
    if (const auto &kp = m_core.keypair(); kp.valid())
        m_keypairTimer.start(clampDelayMs(kp.validTo - 600 - now()));
}

void Session::watchNetwork()
{
    if (m_netFd >= 0)
        return;
    m_netFd = ::socket(AF_NETLINK, SOCK_RAW | SOCK_NONBLOCK | SOCK_CLOEXEC, NETLINK_ROUTE);
    if (m_netFd < 0)
        return;
    sockaddr_nl sa {};
    sa.nl_family = AF_NETLINK;
    sa.nl_groups = RTMGRP_IPV4_IFADDR | RTMGRP_IPV6_IFADDR;
    if (::bind(m_netFd, reinterpret_cast<sockaddr *>(&sa), sizeof sa) < 0) {
        ::close(m_netFd);
        m_netFd = -1;
        return;
    }
    m_netWatch = std::make_unique<IoWatch>(m_netFd, EPOLLIN, [this](uint32_t) {
        char buf[8192];
        while (::recv(m_netFd, buf, sizeof buf, 0) > 0) {
        }
        m_netTimer.start(2000);   // settle, then race once
    });
}

void Session::logout(ipc::Reply reply)
{
    const std::string token = jstr(m_store.data(), "accountToken");
    if (!token.empty()) {
        http::Request r;
        r.method = "POST";
        r.url = m_config.bases.accounts + "/accounts/3/logout";
        r.headers = {{"Content-Type", "application/x-www-form-urlencoded;charset=utf-8"}};
        r.body = "token=" + http::urlEncode(token);
        m_cloud.applyCloudTls(r);
        http::Client::instance().send(r, [](http::Response &) {});   // best effort; local state goes regardless
    }
    m_core.cancelRace();
    {
        auto pages = std::move(m_pages);
        m_pages.clear();
        for (auto &[h, run] : pages) {
            run->cancelled = true;
            if (run->httpId)
                m_core.cancel(run->httpId);
        }
        for (auto &[h, run] : pages)
            if (run->h.onDone)
                run->h.onDone(false, "cancelled", 0);
    }
    m_readyWaiters.clear();
    m_grantTimer.stop();
    m_keypairTimer.stop();
    m_retryTimer.stop();
    m_cloud.logout();
    m_core.setCore({}, {});
    m_core.setKeypair({});
    setReady(false);
    m_props.set("cores", Json::array());
    m_props.set("coreId", "");
    m_props.set("profiles", Json::array());
    m_props.set("profileId", "");
    publishConnection("idle");
    setSessionState("loggedOut");
    loggedOut.emit();
    if (reply)
        reply(true, Json::object());
}

} // namespace arc
