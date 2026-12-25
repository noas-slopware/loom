// Login, the ARC grant, Core discovery and selection, the Core keypair and its renewal, the
// endpoint race (again on failure and on network changes), profiles. Owns the CoreConnection.
//
// Props: session, loginUrl, cores, coreId, connection, profiles, profileId, constants (AppConstants).
#pragma once

#include "AppConstants.h"
#include "ArtistNames.h"
#include "Cloud.h"
#include "Config.h"
#include "Core.h"
#include "Store.h"

#include "base/Loop.h"
#include "base/Signal.h"
#include "ipc/PropStore.h"
#include "ipc/Server.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace arc {

class Session {
public:
    Session(Config &config, Store &store, ipc::PropStore &props);
    ~Session();

    void start();
    void registerCalls(ipc::Server &server);
    bool setProp(const std::string &name, const Json &value);

    Cloud &cloud() { return m_cloud; }
    AppConstants &appConstants() { return m_apk; }
    CoreConnection &core() { return m_core; }
    bool ready() const { return m_ready; }
    // Offline mode (docs/arc-protocol.md 18): forced = the Settings switch (nothing goes to the Core or the cloud);
    // offline() is that or the Core being unreachable.
    bool forcedOffline() const { return m_forcedOffline; }
    bool offline() const;
    void setForcedOffline(bool on);
    std::string profileId() const;
    std::string arcZone() const { return loom::base::jstr(m_store.data(), "arcZone"); }
    std::string mobileId() const { return loom::base::jstr(m_store.data(), "mobileId"); }

    // Sealed Core call; reconnects / renews the keypair and retries once when that is the problem.
    void coreCall(const std::string &route, const Json &body, std::function<void(CoreReply &)> done, int timeoutMs = 20000);
    // Page with the same retry (only before the first fragment arrived). Returns a handle for cancelPage.
    uint64_t corePage(const std::string &route, const Json &body, CoreConnection::PageHandlers h);
    void cancelPage(uint64_t handle);
    // Runs fn once the Core is connected with a profile (at once when it is).
    void whenReady(std::function<void()> fn);


    // A login code URL from the browser (roonarc://login?code=...).
    void handleCallback(const std::string &url, ipc::Reply reply);

    loom::base::Signal<> readyChanged;
    loom::base::Signal<> endpointChanged;
    loom::base::Signal<> profileChanged;
    loom::base::Signal<> loggedOut;
    loom::base::Signal<> offlineChanged;

private:
    void setSessionState(const std::string &state, const std::string &error = {});
    void publishCores();
    void publishConnection(const std::string &state, const std::string &error = {});
    void afterLogin();
    void discover(std::function<void(bool)> then = {});
    void selectCore(const std::string &coreId, ipc::Reply reply = {});
    void ensureKeypair(bool force, std::function<void(bool, const std::string &)> then);
    void connect(bool renewKeypairFirst = false);
    void onConnected();
    void loadProfiles();
    void setReady(bool on);
    void armRenewals();
    void scheduleRetry();
    void watchNetwork();
    void logout(ipc::Reply reply);
    void publishOffline();

    Config &m_config;
    Store &m_store;
    ipc::PropStore &m_props;
    AppConstants m_apk;
    Cloud m_cloud;
    CoreConnection m_core;
    bool m_ready = false;
    bool m_forcedOffline = false;
    bool m_autoOffline = false;
    bool m_connecting = false;
    std::vector<std::function<void()>> m_readyWaiters;
    // Core calls waiting for the connection: run when ready, answered "offline" when the session goes offline.
    std::vector<std::pair<std::function<void()>, std::function<void()>>> m_callWaiters;
    loom::base::Timer m_grantTimer, m_keypairTimer, m_retryTimer, m_netTimer;
    int m_retryDelayMs = 5000;
    int m_grantRetryMs = 5000;   // a failed grant renewal is tried again with back-off
    int m_netFd = -1;
    std::unique_ptr<loom::base::IoWatch> m_netWatch;
    struct PageRun;
    // Hands a page's fragments on in order, each once the names its album lines need are known; then its end.
    void deliverPage(uint64_t handle, const std::shared_ptr<PageRun> &run);
    // Asks the Core what these artists are called in each of the languages. Without an answer the lines stay as they came.
    void lookUpNames(const std::set<std::string> &ids, const std::vector<std::string> &languages, std::function<void()> then);
    ArtistNames m_names;
    std::map<uint64_t, std::shared_ptr<PageRun>> m_pages;
    uint64_t m_nextPage = 0;
    loom::base::Lifetime m_life;
};

} // namespace arc
