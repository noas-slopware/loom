// LiveSource2: what Roon's client learns about the network beside the Core link (parity round 2, agent H):
//  - SH-75: the Core refusing our version. Roon's RemoteBrokerV2.Authenticate gets InvalidVersionResponse
//    instead of ConnectResponse, keeps the link (the Core then sends UpdatesChangedResponse with its own update
//    state and accepts CheckForUpdatesRequest / DownloadAndInstallRequest / RelaunchRequest on it) and
//    login.broo `win_disconnected_broker` draws the cases from `invalid_version_reason`, `branch_name` and both
//    sides' `updates`. Prop `coreVersionMismatch`.
//  - ST-81: "Find Roon OS" (`dialog_configure_roonos`, RootBase.method_scan_for_roonboxes): a SOOD
//    `who_has_service_id` query, answers for 10 s, and Roon's internet discovery for "com.roonlabs.roonos.config.http"
//    (RoonDiscovery2), answers for 20 s; rows merged by serial (a LAN answer replaces an internet one, never the
//    reverse: settings.broo's add callback). Prop `roonOs`.
//  - ST-203 / ST-204: Roon Bridges (RoonBridges, RoonBridgeDiscovery, RoonBridge, RoonBridgeUpdates): a SOOD
//    `service_id` query on start and on refresh plus the internet query for "com.roonlabs.roonbridge.tcp" (every local
//    endpoint it names is added to SOOD's unicast targets, AddUserIP, and SOOD asked again after 1 s; "roonbridge/"
//    devices are discovered directly too), an rnet JSON link to each bridge with `updates_subscribe`, the bridge's
//    update requests. Prop `roonBridges`.
// See docs/ipc-protocol.md "Version mismatch, Roon OS and Roon Bridges".
#include "LiveSource2.h"
#include "LiveRows2.h"

#include "RoonDiscovery2.h"

#include "roon2/RnetJsonClient.h"
#include "roon2/SoodQuery.h"
#include "roon2/intern/Connection.h"
#include "roon2/intern/Session.h"

#include "base/Log.h"
#include "base/Strings.h"
#include "base/Socket.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <functional>
#include <set>

namespace loom::daemon2 {

using namespace loom::intern2;
using namespace loom::daemon2::live;
using loom::base::Json;
using loom::base::jbool;
using loom::base::jget;
using loom::base::jhas;
using loom::base::jint;
using loom::base::jstr;

namespace {

constexpr const char *kRoonBoxServiceId = "ecb37afa-665f-4693-9fba-54823b6f1ff1";    // RootBase.RoonBoxDiscoveryServiceId
constexpr const char *kRoonBridgeServiceId = "5a955bb8-9673-4f8d-9437-4c6b7b18fba8";  // RoonBridgeDiscovery.RoonBridgeServiceId
constexpr int kRoonOsScanMs = 10000;     // method_scan_for_roonboxes: Thread.Sleep(10000) then donecb
constexpr int kBridgeScanMs = 3000;
constexpr int kBridgeConnectTries = 6;   // RoonBridge.MaxConnectIter
constexpr int kBridgeFirstDelayMs = 500; // RoonBridge.FirstConnectDelay
constexpr int kRoonOsInternetMs = 20000; // method_scan_for_roonboxes: internetquery.Dispose() after 20000 ms
constexpr int kBridgeDebounceMs = 1000;  // RoonBridgeDiscovery.DebounceInterval
constexpr const char *kRoonOsHttpService = "com.roonlabs.roonos.config.http";
constexpr const char *kRoonBridgeTcpService = "com.roonlabs.roonbridge.tcp";

// Guid.Parse: 32 hex digits, bare ("N"), hyphenated 8-4-4-4-12 ("D"), in braces ("B") or parentheses ("P").
bool guidParses(std::string g)
{
    if (g.size() == 38 && ((g.front() == '{' && g.back() == '}') || (g.front() == '(' && g.back() == ')')))
        g = g.substr(1, 36);
    if (g.size() == 36) {
        if (g[8] != '-' || g[13] != '-' || g[18] != '-' || g[23] != '-')
            return false;
        std::erase(g, '-');
    }
    return g.size() == 32 && std::all_of(g.begin(), g.end(), [](char c) { return std::isxdigit(uint8_t(c)); });
}

// UpdateStatus names as Roon sends them ("UpToDate", "Available", ...) in the `updates` prop's lowerCamel form.
std::string statusName(const std::string &s)
{
    if (s.empty())
        return s;
    std::string out = s;
    out[0] = char(std::tolower(uint8_t(out[0])));
    return out;
}

// login.broo / settings: the branch's own name on a card ("Roon 2.0", "Roon 1.8 Legacy", "Roon 1.8", else capitalised).
std::string branchLabel(const std::string &b)
{
    if (b == "production")
        return "Roon 2.0";
    if (b == "production1x")
        return "Roon 1.8 Legacy";
    if (b == "stable")
        return "Roon 1.8";
    std::string out = b;
    if (!out.empty())
        out[0] = char(std::toupper(uint8_t(out[0])));
    return out;
}

Json versionJson(const Json &v)
{
    if (!v.is_object())
        return nullptr;
    return Json{{"displayValue", jstr(jget(v, "DisplayValue"))}, {"machineValue", jget(v, "MachineValue")}, {"branch", jstr(jget(v, "Branch"))}};
}

Json bridgeVersionJson(const Json &v)
{
    if (!v.is_object())
        return nullptr;
    return Json{{"displayValue", jstr(jget(v, "display_value"))}, {"machineValue", jget(v, "machine_value")}, {"branch", jstr(jget(v, "branch"))}};
}

// RemoteUpdates.NotifyChanged's view of an UpdatesChangedResponse, plus Roon's flags on it.
Json serverUpdates(const Json &m)
{
    const std::string status = statusName(jstr(jget(m, "Status")));
    Json u{{"supported", jbool(jget(m, "IsSupported"))},
           {"status", status},
           {"progress", jget(m, "Progress")},
           {"currentVersion", versionJson(jget(m, "CurrentVersion"))},
           {"availableVersion", versionJson(jget(m, "AvailableVersion"))}};
    // win_disconnected_broker: remote_update_available / _error / _working.
    u["updateAvailable"] = status == "available" || status == "pending";
    u["updateError"] = status == "error";
    u["updateWorking"] = status == "downloading" || status == "installing";
    return u;
}

} // namespace

struct LiveSource2::LinkState {
    Json mismatch = Json::object();   // the last InvalidVersionResponse + the Core's updates, {} when none
    Json serverUpdates;               // UpdatesChangedResponse while refused
    // Roon OS
    std::unique_ptr<roon2::SoodQuery> roonOsQuery;
    std::vector<loom::base::ScopedConnection> roonOsConns, bridgeConns;
    Json roonOsItems = Json::array();
    bool roonOsSearching = false;
    std::unique_ptr<discovery::Query> roonOsInternet;   // until 20 s after the scan starts
    std::unique_ptr<loom::base::Timer> roonOsInternetEnd;
    std::vector<loom::base::ScopedConnection> roonOsInternetConns;
    // Connection.AddUserIP: the addresses the internet discovery named, asked by SOOD unicast from then on.
    std::set<std::string> userIps;
    // Roon Bridges
    struct Bridge {
        Json data;   // uniqueId, machineName, machineId, ipAddress, port, osVersion, isDev
        std::unique_ptr<roon2::RnetJsonClient> client;
        std::unique_ptr<loom::base::Timer> retry;
        Json updates;   // the bridge's `updates` object (updates_subscribe), null before
        bool connected = false;
        int attempt = 0;
        int delayMs = kBridgeFirstDelayMs;
        std::vector<loom::base::ScopedConnection> conns;
    };
    std::unique_ptr<roon2::SoodQuery> bridgeQuery;
    std::map<std::string, std::unique_ptr<Bridge>> bridges;   // by unique_id
    std::unique_ptr<discovery::Query> bridgeInternet;          // RoonBridgeDiscovery._internetquery
    std::vector<loom::base::ScopedConnection> bridgeInternetConns;
    std::unique_ptr<loom::base::Timer> bridgeDebounce;        // RefreshAfterInternetDiscovery
    std::function<void(const Json &)> bridgeFound;            // RoonBridges.ev_roonbridge_discovered
    std::function<void()> bridgeSood;                         // RoonBridgeDiscovery.Refresh(dointernetdiscovery: false)
    std::vector<loom::base::ScopedConnection> conns;
};

LiveSource2::LinkState &LiveSource2::link()
{
    if (!m_link)
        m_link = std::make_shared<LinkState>();
    return *m_link;
}

// ---- SH-75: the Core refuses our version --------------------------------------------------------------------------

void LiveSource2::watchConnectVersion(Session *s)
{
    // The prop stays while a refused Core is retried; a ConnectResponse (accepted) clears it.
    if (!s)
        return;
    const std::string coreName = m_core.name;
    m_sessionConns.push_back(s->connectMessage.scoped([this, coreName](const Json &msg) {
        LinkState &L = link();
        const std::string type = jstr(jget(msg, "_type"));
        if (type.ends_with(".InvalidVersionResponse")) {
            const Json ours = Connection::ourConnectRequest();
            const std::string reason = jstr(jget(msg, "Reason"));
            const std::string serverBranch = jstr(jget(msg, "ServerBranch"));
            const std::string localBranch = jstr(jget(ours, "ClientBranch"));
            Json m{{"active", true},
                   {"coreName", coreName},
                   // RemoteBrokerV2: anything but IncompatibleBranch is IncompatibleProtocol (a missing Reason too).
                   {"reason", reason == "IncompatibleBranch" ? "incompatibleBranch" : "incompatibleProtocol"},
                   {"serverBranch", serverBranch},
                   {"serverBranchLabel", branchLabel(serverBranch)},
                   {"serverProtocolVersion", jstr(jget(msg, "ProtocolVersion"))},
                   {"serverProtocolHash", jstr(jget(msg, "ProtocolHash"))},
                   {"localBranch", localBranch},
                   {"localBranchLabel", branchLabel(localBranch)},
                   {"localProtocolVersion", jstr(jget(ours, "ProtocolVersion"))},
                   {"localProtocolHash", jstr(jget(ours, "ProtocolHash"))}};
            L.mismatch = m;
        } else if (type.ends_with(".UpdatesChangedResponse")) {
            L.serverUpdates = serverUpdates(msg);
        } else {
            if (type.ends_with(".ConnectResponse") && !L.mismatch.empty()) {   // accepted: the normal path
                L.mismatch = Json::object();
                L.serverUpdates = nullptr;
                m_roon.props().set("coreVersionMismatch", L.mismatch);
            }
            return;
        }
        if (!jbool(jget(L.mismatch, "active")))
            return;
        Json m = L.mismatch;
        const Json u = L.serverUpdates.is_object() ? L.serverUpdates : Json{{"supported", false}, {"status", ""}};
        m["serverUpdates"] = u;
        // login.broo win_disconnected_broker's variables, from the same inputs.
        const std::string remote = jstr(m["serverBranch"]), local = jstr(m["localBranch"]);
        auto pair = [&](const char *a, const char *b) { return (remote == a && local == b) || (remote == b && local == a); };
        const bool wrongProtocol = jstr(m["reason"]) == "incompatibleProtocol";
        const bool wrongBranch = jstr(m["reason"]) == "incompatibleBranch";
        const bool roon2AndLegacy = pair("production", "production1x");
        const bool roon2AndStable = pair("production", "stable");
        const bool legacyAndStable = pair("production1x", "stable");
        const std::string st = jstr(jget(u, "status"));
        const bool coreNotCompatible = remote == "stable" && jbool(jget(u, "supported")) && (st == "upToDate" || st == "error");
        m["wrongProtocol"] = wrongProtocol;
        m["wrongBranch"] = wrongBranch;
        m["roon2AndLegacy"] = roon2AndLegacy;
        m["roon2AndStable"] = roon2AndStable;
        m["legacyAndStable"] = legacyAndStable;
        m["coreNotCompatible"] = coreNotCompatible;
        // Loom has no updater of its own, so "this device" is never "Not compatible" on its own updates.
        m["notCompatible"] = coreNotCompatible;
        // Which block the window shows (several can show at once in Roon; this is the first that does).
        m["screen"] = wrongProtocol                                                         ? "softwareUpdateNeeded"
                    : wrongBranch && !roon2AndLegacy && !roon2AndStable && !legacyAndStable ? "incompatibleVersions"
                    : roon2AndLegacy || legacyAndStable                                     ? "legacy"
                    : roon2AndStable                                                        ? "upgrade"
                                                                                            : "incompatibleVersions";
        m["updateNowVisible"] = jbool(jget(u, "updateAvailable")) && !roon2AndLegacy && !legacyAndStable;
        m["retryNowVisible"] = jbool(jget(u, "updateError")) && !roon2AndLegacy && !legacyAndStable;
        m_roon.props().set("coreVersionMismatch", m);
    }));
}

// ---- ST-81: Roon OS devices -----------------------------------------------------------------------------------------

namespace {
Json roonOsProp(bool searching, const Json &items) { return Json{{"searching", searching}, {"items", items}}; }
} // namespace

// ---- ST-203 / ST-204: Roon Bridges ------------------------------------------------------------------------------------

namespace {
Json bridgeRow(const Json &data, const Json &updates, bool connected)
{
    Json row = data;
    row["connected"] = connected;
    Json u{{"supported", false}};
    if (updates.is_object() && jbool(jget(updates, "is_supported"))) {
        const std::string status = statusName(jstr(jget(updates, "status")));
        u = Json{{"supported", true},
                 {"status", status},
                 {"progress", jget(updates, "progress")},
                 {"updateMode", jget(updates, "update_mode")},
                 {"currentVersion", bridgeVersionJson(jget(updates, "current_version"))},
                 {"availableVersion", bridgeVersionJson(jget(updates, "available_version"))},
                 // settings About: "Click here to install" (Available), "Click here to relaunch" (Pending).
                 {"installVisible", status == "available"},
                 {"relaunchVisible", status == "pending"}};
    }
    row["updates"] = u;
    return row;
}
} // namespace

void LiveSource2::startNetworkDevices()
{
    LinkState &L = link();
    m_roon.props().set("coreVersionMismatch", Json::object());
    m_roon.props().set("roonOs", roonOsProp(false, L.roonOsItems));
    m_roon.props().set("roonBridges", Json{{"searching", false}, {"items", Json::array()}});
    handleLinkCommand("roonBridgesRefresh", Json::object());
}

bool LiveSource2::handleLinkCommand(const std::string &command, const Json &args)
{
    static const std::set<std::string> mine{"coreVersionCheck", "coreVersionUpdate", "roonOsScan", "roonBridgesRefresh", "roonBridgeUpdate"};
    if (!mine.contains(command))
        return false;
    LinkState &L = link();

    auto publishBridges = [this] {
        LinkState &L = link();
        Json items = Json::array();
        for (const auto &[id, b] : L.bridges)
            if (b->connected)   // RoonBridges.ConnectedRoonBridges: only the connected ones show
                items.push_back(bridgeRow(b->data, b->updates, true));
        m_roon.props().set("roonBridges", Json{{"searching", L.bridgeQuery && L.bridgeQuery->running()}, {"items", items}});
    };

    if (command == "coreVersionCheck" || command == "coreVersionUpdate") {
        if (!m_session || !m_session->invalidVersion())
            return true;
        if (command == "coreVersionCheck") {
            m_session->sendUpdateRequest("CheckForUpdatesRequest");
            return true;
        }
        // "Update now": `.updates .status 'Available' .download_and_install 'Pending' .relaunch`.
        const std::string st = jstr(jget(L.serverUpdates, "status"));
        if (st == "available")
            m_session->sendUpdateRequest("DownloadAndInstallRequest");
        else if (st == "pending")
            m_session->sendUpdateRequest("RelaunchRequest");
        return true;
    }

    // SOOD's unicast targets: the configured Core, the Core we talk to, and what the internet discovery named.
    auto unicast = [this] {
        std::vector<std::string> hosts{m_roon.manualCoreHost(), m_core.host};
        for (const std::string &ip : link().userIps)
            hosts.push_back(ip);
        return hosts;
    };
    // dialog_configure_roonos's add callback: the same serial replaces a row when that row came from the internet or the
    // new one didn't, else it stays; a new serial is appended.
    auto addRoonBox = [this](const Json &box) {
        LinkState &L = link();
        for (Json &x : L.roonOsItems)
            if (jstr(x["serial"]) == jstr(box["serial"])) {
                if (jbool(x["isInternetDiscovery"]) || !jbool(box["isInternetDiscovery"]))
                    x = box;
                m_roon.props().set("roonOs", roonOsProp(L.roonOsSearching, L.roonOsItems));
                return;
            }
        L.roonOsItems.push_back(box);
        m_roon.props().set("roonOs", roonOsProp(L.roonOsSearching, L.roonOsItems));
    };

    if (command == "roonOsScan") {
        if (L.roonOsQuery && L.roonOsQuery->running())
            return true;
        L.roonOsItems = Json::array();
        L.roonOsConns.clear();
        L.roonOsSearching = true;
        L.roonOsQuery = std::make_unique<roon2::SoodQuery>(m_loop);
        L.roonOsConns.push_back(L.roonOsQuery->reply.scoped([addRoonBox](const Json &p, const std::string &sender) {
            // ev_sood_roonbox_message: service_id must be the Roon OS one; IP is the sender.
            if (loom::base::toLowerAscii(jstr(jget(p, "service_id"))) != kRoonBoxServiceId)
                return;
            const auto port = loom::base::parseInt32(jstr(jget(p, "http_port")));
            if (!port || !jhas(p, "display_version") || !jhas(p, "device_vendor") || !jhas(p, "device_model") || !jhas(p, "serial_number"))
                return;   // Convert.ToInt32 / data[...] threw: the answer is dropped
            Json box{{"ip", sender},
                     {"webPort", *port},
                     {"version", jstr(jget(p, "display_version"))},
                     {"vendor", jstr(jget(p, "device_vendor"))},
                     {"model", jstr(jget(p, "device_model"))},
                     {"serial", jstr(jget(p, "serial_number"))},
                     {"isInternetDiscovery", false}};
            box["url"] = std::format("http://{}:{}/", sender, *port);   // the row opens http://<ip>:<web_port>/
            addRoonBox(box);
        }));
        L.roonOsConns.push_back(L.roonOsQuery->finished.scoped([this] {
            LinkState &L = link();
            L.roonOsSearching = false;
            m_roon.props().set("roonOs", roonOsProp(false, L.roonOsItems));
        }));
        m_roon.props().set("roonOs", roonOsProp(true, L.roonOsItems));
        L.roonOsQuery->query({{"who_has_service_id", kRoonBoxServiceId}}, kRoonOsScanMs, unicast());
        // ServiceManager.Client.Query(["com.roonlabs.roonos.config.http"], ["addr:__ADDR__"]): "roonos/" devices, a row per
        // IPv4 local endpoint of their config service, web port from the first one; disposed after 20 s.
        L.roonOsInternetConns.clear();
        L.roonOsInternet = std::make_unique<discovery::Query>(std::vector<std::string>{kRoonOsHttpService}, std::vector<std::string>{"addr:__ADDR__"},
                                                              m_state.settingsFile(), m_loop);
        L.roonOsInternetConns.push_back(L.roonOsInternet->deviceFound.scoped([addRoonBox](const discovery::Device &d) {
            if (!d.deviceId.starts_with("roonos/"))
                return;
            const auto svc = std::find_if(d.services.begin(), d.services.end(), [](const discovery::Service &x) { return x.serviceId == kRoonOsHttpService; });
            if (svc == d.services.end() || svc->localEndpoints.empty())
                return;
            const Json &props = d.properties;
            for (const char *k : {"displayVersion", "vendor", "model", "serialNumber"})
                if (!jget(props, k).is_string())
                    return;   // GetString threw
            std::string firstHost;
            int webPort = 0;
            if (!discovery::endpointHostPort(svc->localEndpoints.front(), firstHost, webPort))
                return;
            for (const std::string &ep : svc->localEndpoints) {
                std::string host;
                int port = 0;
                if (!discovery::endpointHostPort(ep, host, port) || !loom::base::isIpv4Literal(host))
                    continue;   // EnsureIPv4Address
                Json box{{"ip", host},
                         {"webPort", webPort},
                         {"version", jstr(props, "displayVersion")},
                         {"vendor", jstr(props, "vendor")},
                         {"model", jstr(props, "model")},
                         {"serial", jstr(props, "serialNumber")},
                         {"isInternetDiscovery", true}};
                box["url"] = std::format("http://{}:{}/", host, webPort);
                addRoonBox(box);
            }
        }));
        L.roonOsInternetEnd = std::make_unique<loom::base::Timer>(m_loop);
        L.roonOsInternetEnd->setSingleShot(true);
        L.roonOsInternetEnd->setCallback([this] {
            LinkState &L = link();
            L.roonOsInternetConns.clear();
            m_loop.deleteLater(std::move(L.roonOsInternet));
        });
        L.roonOsInternetEnd->start(kRoonOsInternetMs);
        L.roonOsInternet->query();
        return true;
    }

    if (!L.bridgeFound) {
        // RoonBridges.ev_roonbridge_discovered: not a dev build (we aren't one), protocol 1; the same bridge by id or by
        // address and port is updated (RoonBridge.Update: only when the known data came from the internet or the new
        // data didn't), else a RoonBridge is made and connects.
        L.bridgeFound = [this, publishBridges](const Json &data) {
            LinkState &L = link();
            if (jbool(data["isDev"]) || jint(data["protocolVersion"]) != 1)
                return;
            const std::string uniqueId = jstr(data["uniqueId"]), address = jstr(data["ipAddress"]);
            const int tcpPort = jint(data["port"]);
            LinkState::Bridge *found = nullptr;
            for (auto &[id, b] : L.bridges)
                if (id == uniqueId || (jstr(b->data["ipAddress"]) == address && jint(b->data["port"]) == tcpPort)) {
                    found = b.get();
                    break;
                }
            if (found) {
                if (jbool(found->data["isInternetDiscovery"]) || !jbool(data["isInternetDiscovery"]))
                    found->data = data;
                publishBridges();
                return;
            }
            auto b = std::make_unique<LinkState::Bridge>();
            LinkState::Bridge *br = b.get();
            br->data = data;
            br->client = std::make_unique<roon2::RnetJsonClient>(m_loop);
            br->retry = std::make_unique<loom::base::Timer>(m_loop);
            br->retry->setSingleShot(true);
            br->retry->setCallback([br] { br->client->connectTo(jstr(br->data["ipAddress"]), uint16_t(jint(br->data["port"]))); });
            br->conns.push_back(br->client->connected.scoped([br, publishBridges] {
                br->connected = true;
                br->attempt = 0;
                br->delayMs = kBridgeFirstDelayMs;
                // RoonBridgeUpdates ctor: updates_subscribe; every answer carries `updates`.
                br->client->request(Json{{"request", "updates_subscribe"}}, [br, publishBridges](const Json &m, bool) {
                    if (jget(m, "updates").is_object())
                        br->updates = jget(m, "updates");
                    publishBridges();
                });
                publishBridges();
            }));
            br->conns.push_back(br->client->disconnected.scoped([this, uniqueId, br, publishBridges](const std::string &) {
                const bool wasConnected = br->connected;
                br->connected = false;
                br->updates = nullptr;
                if (wasConnected) {   // State.Disconnected: start over after 500 ms
                    br->attempt = 1;
                    br->delayMs = kBridgeFirstDelayMs;
                    br->retry->start(kBridgeFirstDelayMs);
                } else if (++br->attempt >= kBridgeConnectTries) {   // ConnectionFailed: give up, forget it
                    m_loop.invokeLater([this, uniqueId] { link().bridges.erase(uniqueId); });
                } else {
                    br->retry->start(br->delayMs);
                    br->delayMs = int(br->delayMs * 1.5);
                }
                publishBridges();
            }));
            br->attempt = 1;
            br->client->connectTo(address, uint16_t(tcpPort));
            L.bridges[uniqueId] = std::move(b);
        };
        // RoonBridgeDiscovery.Refresh's SOOD half: {service_id} to the network and every unicast target.
        L.bridgeSood = [this, publishBridges, unicast] {
            LinkState &L = link();
            L.bridgeConns.clear();
            if (L.bridgeQuery)
                m_loop.deleteLater(std::move(L.bridgeQuery));
            L.bridgeQuery = std::make_unique<roon2::SoodQuery>(m_loop);
            L.bridgeConns.push_back(L.bridgeQuery->reply.scoped([this](const Json &p, const std::string &sender) {
                // RoonBridgeDiscovery.ev_data: every field must be there, service id the bridge's.
                const std::string uniqueId = jstr(jget(p, "unique_id"));
                const auto tcpPort = loom::base::parseInt32(jstr(jget(p, "tcp_port")));
                const auto protocol = loom::base::parseInt32(jstr(jget(p, "protocol_version")));
                if (loom::base::trimmed(uniqueId).empty() || loom::base::toLowerAscii(jstr(jget(p, "service_id"))) != kRoonBridgeServiceId
                    || !jhas(p, "machine_name") || !jhas(p, "machine_id") || !jhas(p, "os_version") || !tcpPort || !protocol)
                    return;
                link().bridgeFound(Json{{"uniqueId", uniqueId},
                                        {"machineName", jstr(jget(p, "machine_name"))},
                                        {"machineId", jstr(jget(p, "machine_id"))},
                                        {"ipAddress", sender},
                                        {"port", *tcpPort},
                                        {"osVersion", jstr(jget(p, "os_version"))},
                                        {"protocolVersion", *protocol},
                                        {"isDev", jstr(jget(p, "is_dev")) == "1"},
                                        {"isInternetDiscovery", false}});
            }));
            L.bridgeConns.push_back(L.bridgeQuery->finished.scoped([publishBridges] { publishBridges(); }));
            L.bridgeQuery->query({{"service_id", kRoonBridgeServiceId}}, kBridgeScanMs, unicast());
            publishBridges();
        };
    }

    if (command == "roonBridgesRefresh") {
        if (L.bridgeQuery && L.bridgeQuery->running())
            return true;
        L.bridgeSood();
        // The internet half: one query for the bridges' service, asked again (throttled) on every refresh.
        if (!L.bridgeInternet) {
            L.bridgeInternet = std::make_unique<discovery::Query>(std::vector<std::string>{kRoonBridgeTcpService},
                                                                  std::vector<std::string>{"addr:__ADDR__"}, m_state.settingsFile(), m_loop);
            L.bridgeDebounce = std::make_unique<loom::base::Timer>(m_loop);
            L.bridgeDebounce->setSingleShot(true);
            L.bridgeDebounce->setCallback([this] { link().bridgeSood(); });
            L.bridgeInternetConns.push_back(L.bridgeInternet->deviceFound.scoped([this](const discovery::Device &d) {
                LinkState &L = link();
                // ev_internetdevicefound: every service's local endpoints become SOOD unicast targets; a new one asks SOOD
                // again after a 1 s debounce.
                for (const discovery::Service &svc : d.services)
                    for (const std::string &ep : svc.localEndpoints) {
                        std::string host;
                        int port = 0;
                        if (discovery::endpointHostPort(ep, host, port) && loom::base::isIpv4Literal(host) && L.userIps.insert(host).second)
                            L.bridgeDebounce->start(kBridgeDebounceMs);
                    }
                if (!d.deviceId.starts_with("roonbridge/"))
                    return;
                const auto tcp = std::find_if(d.services.begin(), d.services.end(), [](const discovery::Service &x) { return x.serviceId == kRoonBridgeTcpService; });
                if (tcp == d.services.end() || tcp->localEndpoints.empty())
                    return;
                std::string firstHost;
                int tcpPort = 0;
                // Properties.GetInt / GetString / Guid.Parse: anything missing or malformed drops the device.
                const Json &dp = d.properties;
                if (!discovery::endpointHostPort(tcp->localEndpoints.front(), firstHost, tcpPort) || !jget(tcp->properties, "protocolVersion").is_number_integer()
                    || !jget(dp, "osVersion").is_string() || !jget(dp, "machineName").is_string() || !jget(dp, "machineId").is_string()
                    || !guidParses(jstr(dp, "machineId")))
                    return;
                const bool isDev = jget(dp, "isDev").is_boolean() && jbool(dp, "isDev");
                for (const std::string &ep : tcp->localEndpoints) {
                    std::string host;
                    int port = 0;
                    if (!discovery::endpointHostPort(ep, host, port) || !loom::base::isIpv4Literal(host))
                        continue;
                    L.bridgeFound(Json{{"uniqueId", d.deviceId.substr(std::string_view("roonbridge/").size())},
                                       {"machineName", jstr(dp, "machineName")},
                                       {"machineId", jstr(dp, "machineId")},
                                       {"ipAddress", host},
                                       {"port", tcpPort},
                                       {"osVersion", jstr(dp, "osVersion")},
                                       {"protocolVersion", jint(tcp->properties, "protocolVersion")},
                                       {"isDev", isDev},
                                       {"isInternetDiscovery", true}});
                    if (host.starts_with("127."))
                        break;   // IPAddress.IsLoopback
                }
            }));
        }
        L.bridgeInternet->query();
        return true;
    }

    if (command == "roonBridgeUpdate") {
        const auto it = L.bridges.find(jstr(jget(args, "uniqueId")));
        if (it == L.bridges.end() || !it->second->connected)
            return true;
        const std::string action = jstr(jget(args, "action"));
        // RoonBridgeUpdates: check_for_updates, download_and_install, download_and_install_and_relaunch
        // ("Click here to install" and "Click here to relaunch" both send it), set_update_mode.
        // "relaunch" is NOT a request the Bridge knows: Roon's client class sends that name, but the Bridge's
        // RoonBridgeHelperServer only has "updates_relaunch" and answers anything else "InvalidRequest", which
        // left Bridges pending forever (issue #2). Its Updates.Relaunch() is DownloadAndInstallAndRelaunch(), and
        // updates_download_and_install_and_relaunch is the name Roon's own card links use and old Bridges know too.
        static const std::map<std::string, std::string> requests{{"check", "updates_check_for_updates"},
                                                                 {"downloadAndInstall", "updates_download_and_install"},
                                                                 {"install", "updates_download_and_install_and_relaunch"},
                                                                 {"relaunch", "updates_download_and_install_and_relaunch"}};
        Json req;
        if (action == "setUpdateMode")
            req = Json{{"request", "set_update_mode"}, {"mode", jstr(jget(args, "mode"))}};
        else if (const auto r = requests.find(action); r != requests.end())
            req = Json{{"request", r->second}};
        else
            return true;
        const std::string name = jstr(req["request"]), bridge = it->first;
        // The Bridge answers {"status": "Success" | "NotSupported" | "InvalidRequest"}: say when it refused.
        it->second->client->request(req, [name, bridge](const Json &reply, bool) {
            const std::string status = jstr(jget(reply, "status"));
            if (!status.empty() && status != "Success")
                loom::base::logWarning("loomd: Roon Bridge {} refused {}: {}", bridge, name, status);
        });
        return true;
    }
    return false;
}

} // namespace loom::daemon2
