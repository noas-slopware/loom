// LiveSource2: what Roon's client learns about the network beside the Core link (parity round 2, agent H):
//  - SH-75: the Core refusing our version. Roon's RemoteBrokerV2.Authenticate gets InvalidVersionResponse
//    instead of ConnectResponse, keeps the link (the Core then sends UpdatesChangedResponse with its own update
//    state and accepts CheckForUpdatesRequest / DownloadAndInstallRequest / RelaunchRequest on it) and
//    login.broo `win_disconnected_broker` draws the cases from `invalid_version_reason`, `branch_name` and both
//    sides' `updates`. Prop `coreVersionMismatch`.
//  - ST-81: "Find Roon OS" (`dialog_configure_roonos`, RootBase.method_scan_for_roonboxes): a SOOD
//    `who_has_service_id` query, answers for 10 s. Prop `roonOs`.
//  - ST-203 / ST-204: Roon Bridges (RoonBridges, RoonBridgeDiscovery, RoonBridge, RoonBridgeUpdates): a SOOD
//    `service_id` query on start and on refresh, an rnet JSON link to each bridge with `updates_subscribe`, the
//    bridge's update requests. Prop `roonBridges`.
// Roon's internet discovery (ServiceManager.Client.Query against Roon's cloud) is left out: LAN only.
// See docs/ipc-protocol.md "Version mismatch, Roon OS and Roon Bridges".
#include "LiveSource2.h"
#include "LiveRows2.h"

#include "roon2/RnetJsonClient.h"
#include "roon2/SoodQuery.h"
#include "roon2/intern/Connection.h"
#include "roon2/intern/Session.h"

#include "base/Strings.h"

#include <algorithm>
#include <cmath>
#include <format>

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
        const Json cur = jget(u, "currentVersion"), avail = jget(u, "availableVersion");
        // "Version <v> - Read Change Log": go.roonlabs.com/Roon/bridgechangelog?branch=&cv=&nv=
        u["changeLogUrl"] = std::format("http://go.roonlabs.com/Roon/bridgechangelog?branch={}&cv={}&nv={}", jstr(jget(cur, "branch")),
                                        jstr(jget(cur, "machineValue")), jstr(jget(avail, "machineValue")));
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

    if (command == "roonOsScan") {
        if (L.roonOsQuery && L.roonOsQuery->running())
            return true;
        L.roonOsItems = Json::array();
        L.roonOsConns.clear();
        L.roonOsQuery = std::make_unique<roon2::SoodQuery>(m_loop);
        L.roonOsConns.push_back(L.roonOsQuery->reply.scoped([this](const Json &p, const std::string &sender) {
            LinkState &L = link();
            // ev_sood_roonbox_message: service_id must be the Roon OS one; IP is the sender.
            if (loom::base::toLowerAscii(jstr(jget(p, "service_id"))) != kRoonBoxServiceId)
                return;
            const auto port = loom::base::parseInt32(jstr(jget(p, "http_port")));
            Json box{{"ip", sender},
                     {"webPort", port ? *port : 0},
                     {"version", jstr(jget(p, "display_version"))},
                     {"vendor", jstr(jget(p, "device_vendor"))},
                     {"model", jstr(jget(p, "device_model"))},
                     {"serial", jstr(jget(p, "serial_number"))}};
            box["url"] = std::format("http://{}:{}/", sender, port ? *port : 0);   // the row opens http://<ip>:<web_port>/
            for (const Json &x : L.roonOsItems)
                if (jstr(x["ip"]) == sender && jint(x["webPort"]) == jint(box["webPort"]))
                    return;
            L.roonOsItems.push_back(box);
            m_roon.props().set("roonOs", roonOsProp(true, L.roonOsItems));
        }));
        L.roonOsConns.push_back(L.roonOsQuery->finished.scoped([this] {
            LinkState &L = link();
            m_roon.props().set("roonOs", roonOsProp(false, L.roonOsItems));
        }));
        m_roon.props().set("roonOs", roonOsProp(true, L.roonOsItems));
        L.roonOsQuery->query({{"who_has_service_id", kRoonBoxServiceId}}, kRoonOsScanMs, {m_roon.manualCoreHost(), m_core.host});
        return true;
    }

    if (command == "roonBridgesRefresh") {
        if (L.bridgeQuery && L.bridgeQuery->running())
            return true;
        L.bridgeConns.clear();
        L.bridgeQuery = std::make_unique<roon2::SoodQuery>(m_loop);
        L.bridgeConns.push_back(L.bridgeQuery->reply.scoped([this, publishBridges](const Json &p, const std::string &sender) {
            LinkState &L = link();
            // RoonBridgeDiscovery.ev_data: every field must be there, service id the bridge's.
            const std::string uniqueId = jstr(jget(p, "unique_id"));
            const auto tcpPort = loom::base::parseInt32(jstr(jget(p, "tcp_port")));
            const auto protocol = loom::base::parseInt32(jstr(jget(p, "protocol_version")));
            if (loom::base::trimmed(uniqueId).empty() || loom::base::toLowerAscii(jstr(jget(p, "service_id"))) != kRoonBridgeServiceId
                || !jhas(p, "machine_name") || !jhas(p, "machine_id") || !jhas(p, "os_version") || !tcpPort || !protocol)
                return;
            // RoonBridges.ev_roonbridge_discovered: not a dev build (we aren't one), protocol 1.
            if (jstr(jget(p, "is_dev")) == "1" || *protocol != 1)
                return;
            Json data{{"uniqueId", uniqueId},
                      {"machineName", jstr(jget(p, "machine_name"))},
                      {"machineId", jstr(jget(p, "machine_id"))},
                      {"ipAddress", sender},
                      {"port", *tcpPort},
                      {"osVersion", jstr(jget(p, "os_version"))},
                      {"isDev", false}};
            // The same bridge by id, or the same address and port.
            LinkState::Bridge *found = nullptr;
            for (auto &[id, b] : L.bridges)
                if (id == uniqueId || (jstr(b->data["ipAddress"]) == sender && jint(b->data["port"]) == *tcpPort))
                    found = b.get();
            if (found) {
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
            br->conns.push_back(br->client->connected.scoped([this, br, publishBridges] {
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
                    LinkState &L = link();
                    m_loop.invokeLater([this, uniqueId] { link().bridges.erase(uniqueId); });
                    (void)L;
                } else {
                    br->retry->start(br->delayMs);
                    br->delayMs = int(br->delayMs * 1.5);
                }
                publishBridges();
            }));
            br->attempt = 1;
            br->client->connectTo(sender, uint16_t(*tcpPort));
            L.bridges[uniqueId] = std::move(b);
        }));
        L.bridgeConns.push_back(L.bridgeQuery->finished.scoped([publishBridges] { publishBridges(); }));
        L.bridgeQuery->query({{"service_id", kRoonBridgeServiceId}}, kBridgeScanMs, {m_roon.manualCoreHost(), m_core.host});
        publishBridges();
        return true;
    }

    if (command == "roonBridgeUpdate") {
        const auto it = L.bridges.find(jstr(jget(args, "uniqueId")));
        if (it == L.bridges.end() || !it->second->connected)
            return true;
        const std::string action = jstr(jget(args, "action"));
        // RoonBridgeUpdates: check_for_updates, download_and_install, download_and_install_and_relaunch
        // ("Click here to install" / "Click here to relaunch"), relaunch, set_update_mode.
        static const std::map<std::string, std::string> requests{{"check", "updates_check_for_updates"},
                                                                 {"downloadAndInstall", "updates_download_and_install"},
                                                                 {"install", "updates_download_and_install_and_relaunch"},
                                                                 {"relaunch", "relaunch"}};
        if (action == "setUpdateMode") {
            it->second->client->request(Json{{"request", "set_update_mode"}, {"mode", jstr(jget(args, "mode"))}});
        } else if (const auto r = requests.find(action); r != requests.end()) {
            it->second->client->request(Json{{"request", r->second}});
        }
        return true;
    }
    return false;
}

} // namespace loom::daemon2
