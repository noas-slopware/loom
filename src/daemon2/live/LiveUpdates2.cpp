// LiveSource2: Settings > About, the Roon Server card's updates (Broker.Updates): current and
// available version, status and progress, Check for updates, Update (download, install, relaunch)
// and the change log. Port of src/daemon/LiveUpdates.cpp. See docs/ipc-protocol.md "Updates".
#include "LiveSource2.h"
#include "LiveRows2.h"

#include "roon2/intern/Session.h"

namespace loom::daemon2 {

using namespace loom::intern2;
using namespace loom::daemon2::live;
using loom::base::Json;

namespace {
std::string versionText(const Value &v) { return v.get("DisplayValue").toString(); }
std::string statusName(int s)
{
    switch (s) {
    case 0: return "upToDate";
    case 1: return "checking";
    case 2: return "downloading";
    case 3: return "installing";
    case 4: return "available";
    case 5: return "pending";
    case 6: return "error";
    case 7: return "languageDownloading";
    case 8: return "languageInstalling";
    case 9: return "languageError";
    default: return "indeterminate";
    }
}
} // namespace

void LiveSource2::publishUpdates()
{
    if (!m_session || m_session->state() != Session::State::Ready) {
        m_roon.setUpdates(Json::object());
        return;
    }
    const ObjectGraph &g = m_session->graph();
    const RoonObject *broker = g.object(m_session->serviceOid("Broker"));
    const RoonObject *u = broker ? g.object(broker->ref("Updates")) : nullptr;
    if (!u) {
        m_roon.setUpdates(Json::object());
        return;
    }
    Json out = Json::object({
        {"supported", u->field("IsSupported").toBool()},
        {"disabled", u->field("IsDisabled").toBool()},
        {"current", versionText(u->field("CurrentVersion"))},
        {"available", versionText(u->field("AvailableVersion"))},
        {"status", statusName(u->field("Status").toInt())},
        {"progress", u->field("Progress").toJson()},
        {"wasJustUpdated", u->field("WasJustUpdated").toBool()},
        {"hasChangeLog", u->field("HasChangeLog").toBool()},
        {"changeLog", m_updatesChangeLog},
    });
    m_roon.setUpdates(out);
    // A reconnect goes straight to the known address, without a discovery reply: after a Core update this is what says the
    // new version.
    if (const std::string now = loom::base::jstr(out, "current"); m_haveCore && !now.empty() && now != m_core.version) {
        m_core.version = now;
        publishCores();
    }
}

bool LiveSource2::handleUpdatesCommand(const std::string &command, const Json &)
{
    if (command != "updatesCheck" && command != "updatesInstall" && command != "updatesChangeLog" && command != "updatesRelaunch")
        return false;
    if (!m_session || m_session->state() != Session::State::Ready)
        return true;
    const RoonObject *broker = m_session->graph().object(m_session->serviceOid("Broker"));
    const uint64_t u = broker ? broker->ref("Updates") : 0;
    if (!u)
        return true;
    if (command == "updatesCheck") {
        m_session->callNoReply(u, "Updates", "CheckForUpdates", {}, Bytes());
    } else if (command == "updatesInstall") {
        // Roon's "Update" button on the Roon Server card: download, install, relaunch the Core.
        m_session->callNoReply(u, "Updates", "DownloadAndInstallAndRelaunch", {}, Bytes());
    } else if (command == "updatesRelaunch") {
        m_session->callNoReply(u, "Updates", "Relaunch", {}, Bytes());
    } else {
        const auto g = m_life.guard();
        m_session->call(u, "Updates", "GetChangeLog", {"ResultCallback<string>"}, Bytes(), [this, g](const CallResult &r) {
            if (!g || !r.success)
                return;
            m_updatesChangeLog = m_session->graph().decodeReturnValue(r.payload).toString();
            publishUpdates();
        }, 15000);
    }
    return true;
}

} // namespace loom::daemon2
