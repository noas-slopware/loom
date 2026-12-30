// LiveSource without Qt: the Core's own settings the way the official settings_* pages read them: the Roon
// Server card and account (read-only), the Setup tab, Roon ARC (the port and the test: LiveSettingsMore2.cpp), Backups
// (list, back up now; schedules, restore and delete: LiveSettingsMore2.cpp), the Library tab (maintenance, skipped files, analysis speed, import settings), service
// login state (read-only), zone settings (icon, auto standby, volume limits, device setup / identify) and
// pause all / mute all. Port of src/daemon/LiveCoreSettings.cpp. See docs/ipc-protocol.md "Core settings"
// and "Zone settings".
#include "LiveSource2.h"
#include "FeatureTexts2.h"
#include "LiveRows2.h"
#include "RowExtras2.h"
#include "Xlsx2.h"

#include "daemon2/Ipc.h"

#include "roon2/intern/Args.h"
#include "roon2/intern/DeviceCalls.h"
#include "roon2/intern/GapCalls.h"
#include "roon2/intern/Session.h"
#include "roon2/intern/Wire.h"

#include "base/Strings.h"
#include "base/System.h"

#include <algorithm>
#include <format>
#include <initializer_list>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

namespace loom::daemon2 {

using namespace loom::intern2;
using namespace loom::daemon2::live;
using loom::base::Json;

namespace {

// QString::endsWith.
bool endsWithStr(const std::string &s, std::string_view suffix)
{
    return s.size() >= suffix.size() && s.compare(s.size() - suffix.size(), suffix.size(), suffix) == 0;
}

// QString::section('.', -1): the text after the last '.', the whole string when there is none.
std::string lastSection(const std::string &s)
{
    const size_t p = s.rfind('.');
    return p == std::string::npos ? s : s.substr(p + 1);
}

// QVariantMap::value(key): an invalid Value when absent.
const Value &mapValue(const ValueMap &m, const std::string &key)
{
    static const Value none;
    const auto it = m.find(key);
    return it == m.end() ? none : it->second;
}

// .NET DateTime.ToBinary to ms since epoch; 0 when absent.
int64_t ticksToMs(const Value &v)
{
    if (!v.isValid())
        return 0;
    return loom::base::dotnetBinaryToMsSinceEpoch(v.toULongLong());
}

std::string enumName(std::initializer_list<const char *> names, int v)
{
    int i = 0;
    for (const char *n : names)
        if (i++ == v)
            return n;
    return std::to_string(v);
}

std::string loginStatusName(int v)
{
    return enumName({"NotSupported", "Disabled", "NoAccountConfigured", "AttemptingLogin", "LoginSucceeded", "LoginFailed",
                     "InvalidSubscription", "Suspended", "AttemptExpired"}, v);
}

// Roon's row texts for a service status (settings_services); empty for the states it shows no text for.
std::string loginStatusText(int v)
{
    switch (v) {
    case 4: return "Signed in";
    case 2: return "Not configured";
    case 3: return "Attempting login";
    case 5: return "Failed to login";
    case 7: return "Account suspended";
    case 8: return "Account expired";
    case 6: return "Premium account required or account is banned";
    default: return {};
    }
}

ValueList intsOf(const ObjectGraph &g, uint64_t oid)
{
    ValueList out;
    if (const RoonObject *l = g.object(oid))
        for (const Value &v : l->items)
            if (!v.isRef())
                out.push_back(v);
    return out;
}

// QVariant(): null; else the int.
Json nullableInt(const RoonObject *o, const char *f)
{
    const Value v = o ? o->field(f) : Value();
    return v.isValid() ? Json(v.toInt()) : Json(nullptr);
}

Json statusMap(const ObjectGraph &g, uint64_t oid)
{
    const RoonObject *s = g.object(oid);
    if (!s)
        return Json::object();
    return Json::object({
        {"state", s->str("ProgressState")},
        {"percent", nullableInt(s, "ProgressPercent")},
        {"lastSuccessMs", ticksToMs(s->field("LastSuccessfulBackupTimeUtc"))},
        {"lastAutoSuccessMs", ticksToMs(s->field("LastSuccessfulAutoBackupTimeUtc"))},
        {"lastFailedMs", ticksToMs(s->field("LastFailedBackupTimeUtc"))},
        {"lastFailedError", s->str("LastFailedBackupError")},
        {"retentionStalled", s->field("RetentionStalled").toBool()},
    });
}

Json productMap(const ObjectGraph &g, uint64_t oid)
{
    const RoonObject *p = g.object(oid);
    if (!p)
        return Json::object();
    const RoonObject *v = g.object(p->ref("Vendor"));
    return Json::object({
        {"oid", std::to_string(oid)},
        {"name", p->str("FriendlyName")},
        {"model", p->str("ModelName")},
        {"vendor", v ? (v->str("FriendlyName").empty() ? v->str("Name") : v->str("FriendlyName")) : std::string()},
        {"roonReady", p->field("IsRoonReady").toBool()},
        {"roonTested", p->field("IsRoonTested").toBool()},
        {"lineArt", imageKeyOf(g, *p, "LineArtImage")},   // the product's line art (device setup header, picker tiles)
    });
}

} // namespace

void LiveSource2::publishServerSettings()
{
    if (!m_session || m_session->state() != Session::State::Ready) {
        m_roon.setServerSettings(Json::object());
        return;
    }
    const ObjectGraph &g = m_session->graph();
    const RoonObject *broker = g.object(m_session->serviceOid("Broker"));
    const RoonObject *settings = broker ? g.object(broker->ref("Settings")) : nullptr;
    const RoonObject *transport = broker ? g.object(broker->ref("Transport")) : nullptr;
    const RoonObject *mobile = broker ? g.object(broker->ref("Mobile")) : nullptr;
    const RoonObject *accounts = broker ? g.object(broker->ref("Accounts")) : nullptr;
    const RoonObject *account = accounts ? g.object(accounts->ref("Account")) : nullptr;
    auto b = [](const RoonObject *o, const char *f) { return o && o->field(f).toBool(); };
    auto s = [](const RoonObject *o, const char *f) { return o ? o->str(f) : std::string(); };

    Json server = Json::object();
    const std::string base = s(settings, "MachineNameBase");
    server["name"] = base.empty() ? s(settings, "MachineNameDefault") : base;
    server["nameDefault"] = s(settings, "MachineNameDefault");
    server["deviceClass"] = enumName({"Phone", "Tablet", "PC", "Appliance", "Unknown"}, settings ? settings->field("DeviceClass").toInt() : 4);
    server["deviceType"] = settings ? settings->field("DeviceType").toInt() : 0;
    server["hardwareVendor"] = s(broker, "HardwareVendor");
    server["hardwareModel"] = s(broker, "HardwareModel");
    server["platform"] = s(broker, "Platform");
    server["roonOsVersion"] = s(broker, "RoonOSDisplayVersion");
    server["firmwareVersion"] = s(broker, "FirmwareDisplayVersion");
    server["coreName"] = s(broker, "Name");

    // Read-only: no token, no logout. Roon opens "View account info" in the browser; that link carries the token,
    // so it is not offered here.
    Json acc = Json::object();
    acc["status"] = enumName({"NoAccountConfigured", "LoggedIn", "Unauthorized", "Banned", "TokenExpired", "PendingLogin"},
                             accounts ? accounts->field("AccountStatus").toInt() : 0);
    acc["machineStatus"] = enumName({"Licensed", "NeedsAccount", "NeedsLicense", "LicenseExpired", "NeedsBump", "Indeterminate",
                                     "Unauthorized", "Banned", "TokenExpired", "AccountIssue"},
                                    accounts ? accounts->field("MachineStatus").toInt() : 0);
    acc["email"] = s(account, "Email");
    acc["firstName"] = s(account, "FirstName");
    acc["lastName"] = s(account, "LastName");
    acc["country"] = s(account, "Country2ISO");

    Json setup = Json::object();
    setup["name"] = server["name"];
    setup["squeezebox"] = Json::object({{"supported", b(settings, "EnableSqueezeboxSupported")},
                                        {"enabled", b(settings, "EnableSqueezebox")},
                                        {"default", b(settings, "EnableSqueezeboxDefault")},
                                        {"activity", b(settings, "NetworkHasSqueezeboxActivity")}});
    setup["remotes"] = Json::object({{"supported", b(settings, "EnableServerSupported")},
                                     {"enabled", b(settings, "EnableServer")},
                                     {"default", b(settings, "EnableServerDefault")}});
    setup["update"] = Json::object({{"supported", b(settings, "UpdatesSupported")},
                                    {"mode", enumName({"AutoCompatible", "AutoAlways", "AskAlways"}, settings ? settings->field("UpdateMode").toInt() : 0)},
                                    {"default", enumName({"AutoCompatible", "AutoAlways", "AskAlways"}, settings ? settings->field("UpdateModeDefault").toInt() : 0)}});
    Json subnets = Json::array();
    for (const Value &v : intsOf(g, transport ? transport->ref("SongcastDirectSubnets") : 0))
        subnets.push_back(v.toString());
    setup["songcast"] = Json::object({{"supported", b(transport, "SupportsSongcastDirectSubnet")},
                                      {"subnet", s(transport, "SongcastDirectSubnet")},
                                      {"subnets", subnets}});
    setup["hqplayer"] = Json::object({{"supported", b(transport, "SupportsAddHQPlayerAudioDevice")}});

    // Roon ARC (Mobile): read-only. CurrentPort: null automatic, 0 remote access off, else the manual port.
    Json arc = Json::object();
    arc["supported"] = b(mobile, "IsSupported");
    const int tail = mobile ? mobile->field("TailscaleStatus").toInt() : 0;
    const int ras = mobile ? mobile->field("RemoteAccessStatus").toInt() : 0;
    arc["status"] = enumName({"Ready", "AutomaticConfigFailed", "ManualPortInUse", "MultipleNatDetected", "NotReady", "NoInternet"}, ras);
    arc["ready"] = ras == 0;
    arc["portMode"] = enumName({"Automatic", "Manual"}, mobile ? mobile->field("PortSelectMode").toInt() : 0);
    arc["port"] = nullableInt(mobile, "CurrentPort");
    arc["localIp"] = s(mobile, "LocalIPAddress");
    arc["mac"] = s(mobile, "PhysicalAddress");
    arc["externalIp"] = s(mobile, "ExternalIPAddress");
    arc["externalIpv6"] = s(mobile, "ExternalIPv6Address");
    arc["routerExternalIp"] = s(mobile, "RouterExternalIPAddress");
    arc["reason"] = s(mobile, "ReasonForNotReady");
    arc["tailscale"] = enumName({"Unknown", "Ok", "NeedsLogin", "Down", "Unhealthy"}, tail);
    arc["tailscaleText"] =
        tail == 2 ? std::string("Tailscale is not signed in, so remote access is unavailable through that method. Sign in from the Roon OS web configuration page on this device to connect to ARC using Tailscale.")
      : tail == 3 ? std::string("Tailscale appears to be offline, so remote access is currently unavailable.")
      : tail == 4 ? std::string("Tailscale is reporting a problem, so remote access may be impaired.") : std::string();
    arc["upnp"] = b(mobile, "RouterSupportsUPnP");
    arc["natPmp"] = b(mobile, "RouterSupportsNatPmp");
    arc["pcp"] = b(mobile, "RouterSupportsPCP");

    Json out = Json::object({{"server", server}, {"account", acc}, {"setup", setup}, {"arc", arc}});
    decorateServerSettings(out);   // LiveSettingsMore2.cpp
    m_roon.setServerSettings(out);
}

void LiveSource2::publishServiceLogins()
{
    if (!m_session || m_session->state() != Session::State::Ready) {
        m_roon.setServiceLogins(Json::object());
        return;
    }
    const ObjectGraph &g = m_session->graph();
    Json out = Json::array();
    for (const auto &[type, name] : {std::pair<const char *, const char *>{"Tidal", "TIDAL"}, {"Qobuz", "Qobuz"}, {"KKBox", "KKBOX"}, {"Nugs", "nugs"}}) {
        const RoonObject *o = g.first(type);
        if (!o)
            continue;
        const int st = o->field("LoginStatus").toInt();
        Json row = Json::object({{"id", loom::base::toLowerAscii(type)}, {"name", std::string(name)},
                                 {"status", loginStatusName(st)}, {"statusText", loginStatusText(st)},
                                 {"signedIn", st == 4}, {"username", o->str("Username")}});
        if (std::string(type) == "Nugs") {
            row["streamingCapable"] = o->field("IsStreamingCapable").toBool();
            row["validSubscription"] = o->field("HasValidSubscription").toBool();
        }
        out.push_back(row);
    }
    // Scrobbling: the selected profile's connection state. Tokens are never exported.
    if (const RoonObject *p = g.object(profileObjectOid())) {
        for (const auto &[id, name, status, user] : {std::tuple<const char *, const char *, const char *, const char *>{"lastfm", "Last.fm", "LastFmLoginStatus", "LastFmUsername"},
                                                     {"listenbrainz", "ListenBrainz", "ListenBrainzLoginStatus", "ListenBrainzUsername"}}) {
            const int st = p->field(status).toInt();
            out.push_back(Json::object({{"id", std::string(id)}, {"name", std::string(name)},
                                        {"status", loginStatusName(st)}, {"statusText", loginStatusText(st)},
                                        {"signedIn", st == 4}, {"username", p->str(user)}}));
        }
    }
    decorateServiceLogins(out);   // LiveSettingsMore2.cpp
    // Dropbox, for backups (settings_service_row_dropbox).
    if (const RoonObject *d = g.first("Dropbox"); d && d->loaded && d->field("LoginStatus").toInt() != 0) {
        const int st = d->field("LoginStatus").toInt();
        out.push_back(Json::object({{"id", "dropbox"}, {"name", "Dropbox"}, {"connectedTo", "server"},
                                    {"status", loginStatusName(st)}, {"statusText", loginStatusText(st)},
                                    {"signedIn", st == 4}, {"username", d->str("Username")}}));
    }
    decorateSignIns(out);   // LiveAccount2.cpp
    m_roon.setServiceLogins(out);
}

void LiveSource2::publishBackups()
{
    if (!m_session || m_session->state() != Session::State::Ready) {
        m_roon.setBackups(Json::object());
        return;
    }
    const ObjectGraph &g = m_session->graph();
    const RoonObject *broker = g.object(m_session->serviceOid("Broker"));
    const RoonObject *bk = broker ? g.object(broker->ref("Backups")) : nullptr;
    Json schedules = Json::array();
    for (const RoonObject *d : g.resolveItems(bk ? g.object(bk->ref("AutomaticBackups")) : nullptr)) {
        const RoonObject *loc = g.object(d->ref("Location"));
        schedules.push_back(Json::object({
            {"oid", std::to_string(d->oid)},
            {"secondsAfterMidnightLocal", d->field("SecondsAfterMidnightLocal").toInt()},
            {"secondsAfterMidnightUtc", d->field("SecondsAfterMidnightUtc").toInt()},
            {"secondsBetweenBackups", d->field("SecondsBetweenBackups").toInt()},
            {"backupsKept", d->field("NumberOfBackupsKept").toInt()},
            {"location", Json::object({{"oid", std::to_string(d->ref("Location"))},
                                       {"path", loc ? loc->str("DisplayPath") : std::string()},
                                       {"name", loc ? loc->str("Name") : std::string()}})},
            {"status", statusMap(g, d->ref("Status"))},
        }));
    }
    Json immediate = Json::object();
    if (const RoonObject *im = bk ? g.object(bk->ref("ImmediateBackup")) : nullptr)
        immediate = statusMap(g, im->ref("Status"));
    Json restore = Json::object();
    if (const RoonObject *rs = bk ? g.object(bk->ref("RestoreProgress")) : nullptr)
        restore = Json::object({{"state", rs->str("ProgressState")}, {"result", rs->str("ResultStatus")},
                                {"percent", nullableInt(rs, "ProgressPercent")}});
    Json out = Json::object({{"schedules", schedules}, {"immediate", immediate}, {"restore", restore},
                             {"items", m_backupItems}, {"itemsFor", std::to_string(m_backupItemsFor)},
                             {"itemsState", m_backupItemsState}, {"itemsText", m_backupItemsText}});
    decorateBackups(out);   // LiveSettingsMore2.cpp
    m_roon.setBackups(out);
}

void LiveSource2::loadBackupItems(uint64_t location)
{
    const RoonObject *loc = m_session->graph().object(location);
    if (!loc || !endsWithStr(loc->typeName, ".FileSystemEntry"))
        return;
    m_backupItemsFor = location;
    m_backupItems = Json::array();
    // dialog_backups_restore_items: "Loading" until the listing answers.
    m_backupItemsState = "loading";
    m_backupItemsText = "Loading";
    publishBackups();
    const Call c = calls::backupsGetRestoreItems(location);
    const uint64_t backups = m_session->graph().object(m_session->serviceOid("Broker"))->ref("Backups");
    const auto alive = m_life.guard();
    m_session->call(backups, c.service, c.method, c.types, c.args, [this, alive, location](const CallResult &r) {
        if (!alive || m_backupItemsFor != location)
            return;
        Json rows = Json::array();
        if (r.success)
            for (const Value &v : m_session->graph().decodeListReturn(r.payload)) {
                const ValueMap m = v.toMap();
                rows.push_back(Json::object({{"machineName", mapValue(m, "MachineName").toJson()}, {"machineId", mapValue(m, "MachineId").toJson()},
                                             {"backupName", mapValue(m, "BackupName").toJson()}, {"dateMs", ticksToMs(mapValue(m, "DateUtc"))},
                                             {"description", mapValue(m, "Description").toJson()}}));
            }
        // Roon's lines: an error "There was an error retrieving the backup listing (<status>). Please check the backup
        // folder and try again.", none "No backups found. Please check the backup folder and try again." (BackupNotFound:
        // "... Please check your backup location."), else "Backups found".
        if (!r.success) {
            m_backupItemsState = "error";
            m_backupItemsText = r.status == "BackupNotFound"
                                    ? std::string("No backups found. Please check your backup location.")
                                    : std::format("There was an error retrieving the backup listing ({}). Please check the backup folder and try again.", r.status);
        } else {
            m_backupItemsState = "ready";
            m_backupItemsText = rows.empty() ? std::string("No backups found. Please check the backup folder and try again.") : std::string("Backups found");
        }
        m_backupItems = rows;
        publishBackups();
    }, 30000);
}

void LiveSource2::publishLibraryMaintenance()
{
    if (!m_session || m_session->state() != Session::State::Ready) {
        m_roon.setLibraryMaintenance(Json::object());
        return;
    }
    const ObjectGraph &g = m_session->graph();
    const RoonObject *broker = g.object(m_session->serviceOid("Broker"));
    const RoonObject *st = broker ? g.object(broker->ref("Settings")) : nullptr;
    auto b = [&](const char *f) { return st && st->field(f).toBool(); };
    auto n = [&](const char *f) { return st ? st->field(f).toInt() : 0; };
    const std::vector<std::string> speeds{"Off", "Normal", "Fast", "Scheduled"};
    // QStringList::value(i): an empty string when i is out of range.
    auto speedAt = [&](int i) { return i >= 0 && size_t(i) < speeds.size() ? speeds[size_t(i)] : std::string(); };
    Json out = m_maintenance;
    out["analysis"] = Json::object({
        {"supported", b("AnalysisSupported")},
        {"speed", speedAt(n("AnalysisSpeed"))},
        {"speedDefault", speedAt(n("AnalysisSpeedDefault"))},
        {"onDemandSupported", b("OnDemandAnalysisSpeedSupported")},
        {"onDemand", speedAt(n("OnDemandAnalysisSpeed"))},
        {"onDemandDefault", speedAt(n("OnDemandAnalysisSpeedDefault"))},
        {"parallelSupported", b("ParallelAnalysisSupported")},
        {"parallel", n("ParallelAnalysis")},
        {"parallelDefault", n("ParallelAnalysisDefault")},
        {"parallelMax", n("ParallelAnalysisMaxValue")},
        {"scheduleStart", n("BackgroundWorkScheduledStartSecondsAfterMidnight")},
        {"scheduleEnd", n("BackgroundWorkScheduledEndSecondsAfterMidnight")},
        {"scheduleDisabled", b("BackgroundWorkSchedulingDisabled")},
    });
    // ST-142 / ST-139 / ST-140: the Background Work rows' live state (settings_library.broo:181-189, update_bgwork_stale_alert).
    const RoonObject *bw = broker ? g.object(broker->ref("BackgroundWork")) : nullptr;
    const RoonObject *aa = bw ? g.object(bw->ref("AudioAnalysis")) : nullptr;
    const Value lastRun = bw ? bw->field("LastSuccessfulMaintenanceRun") : Value();
    const int64_t lastRunMs = ticksToMs(lastRun);
    constexpr int64_t kStaleMinutes = 10080;   // bits 'roon.client.bgwork_staleness_threshold_minutes', default 10080 (7 days)
    Json &an = out["analysis"];
    an["working"] = aa && aa->field("IsWorking").toBool();
    an["completedItems"] = aa ? aa->field("CompletedItems").toInt() : 0;
    an["totalItems"] = aa ? aa->field("TotalItems").toInt() : 0;
    an["withinWindow"] = bw && bw->field("IsWithinMaintenanceWindow").toBool();
    an["pausedUntilText"] = "Paused until " + formatBackgroundWorkHour(n("BackgroundWorkScheduledStartSecondsAfterMidnight") / 3600);
    an["scheduleStartText"] = formatBackgroundWorkHour(n("BackgroundWorkScheduledStartSecondsAfterMidnight") / 3600);
    an["scheduleEndText"] = formatBackgroundWorkHour(n("BackgroundWorkScheduledEndSecondsAfterMidnight") / 3600);
    an["schedulingEnabled"] = bw && bw->field("BackgroundWorkSchedulingEnabled").toBool();
    an["lastSuccessfulRunMs"] = lastRunMs;
    an["staleThresholdMinutes"] = kStaleMinutes;
    an["stale"] = lastRun.isValid() && lastRunMs > 0 && loom::base::currentMSecsSinceEpoch() > lastRunMs + kStaleMinutes * 60000;
    an["alertSnoozed"] = bw && bw->field("IsAlertSnoozed").toBool();
    m_roon.setLibraryMaintenance(out);
}

void LiveSource2::loadMaintenance()
{
    const Call c = calls::libraryGetMaintenanceInfo();
    const auto alive = m_life.guard();
    m_session->call(m_session->serviceOid("Library"), c.service, c.method, c.types, c.args, [this, alive](const CallResult &r) {
        if (!alive || !r.success)
            return;
        const ObjectGraph &g = m_session->graph();
        const ValueMap m = g.decodeReturnValue(r.payload).toMap();
        m_maintenance["cleanUp"] = features::maintenanceLists(m, [&g](const Value &blob, bool structs) {
            return g.decodeInlineList(blob.toByteArray(), structs ? PropType::Object : PropType::String);
        });
        m_maintenance["counts"] = Json::object({
            {"available", mapValue(m, "AvailableTrackCount").toInt()},
            {"total", mapValue(m, "TotalTrackCount").toInt()},
            {"deleted", mapValue(m, "DeletedTrackCount").toInt()},
            {"unconfigured", mapValue(m, "UnconfiguredStorageTrackCount").toInt()},
            {"disabled", mapValue(m, "DisabledStorageTrackCount").toInt()}});
        publishLibraryMaintenance();
    }, 20000);
}

void LiveSource2::loadSkippedFiles()
{
    const Call c = calls::libraryGetSkippedFiles();
    const auto alive = m_life.guard();
    m_session->call(m_session->serviceOid("Library"), c.service, c.method, c.types, c.args, [this, alive](const CallResult &r) {
        if (!alive)
            return;
        if (!r.success) {
            m_roon.notify(std::format("Roon couldn't list the skipped files ({}).", r.status));
            return;
        }
        const ObjectGraph &g = m_session->graph();
        // Storage location names, by LocationId; and what Roon's page and export use for a location (SkippedFiles.cs): the
        // folder's DisplayPath (Config.Location), else the location's Name.
        std::map<Bytes, std::string> names;
        std::map<Bytes, std::pair<std::string, std::string>> paths;   // {Config.Location.DisplayPath, Name}
        const RoonObject *broker = g.object(m_session->serviceOid("Broker"));
        const RoonObject *locs = broker ? g.object(broker->ref("Locations")) : nullptr;
        for (const RoonObject *l : g.resolveItems(locs ? g.object(locs->ref("Locations")) : nullptr)) {
            names.insert_or_assign(l->field("LocationId").toByteArray(),
                                   l->str("DisplayName").empty() ? l->str("Name") : l->str("DisplayName"));
            const RoonObject *cfg = g.object(l->ref("Config"));
            const RoonObject *entry = cfg ? g.object(cfg->ref("Location")) : nullptr;
            paths.insert_or_assign(l->field("LocationId").toByteArray(),
                                   std::pair{entry ? entry->str("DisplayPath") : std::string(), l->str("Name")});
        }
        Json rows = Json::array();
        for (const Value &v : g.decodeListReturn(r.payload)) {
            const ValueMap m = v.toMap();
            const ValueMap cl = mapValue(m, "ContentLocation").toMap();
            const Bytes locId = mapValue(cl, "LocationId").toByteArray();
            const auto name = names.find(locId);
            const auto where = paths.find(locId);
            const Value size = mapValue(m, "FileSize");
            const std::string rel = mapValue(cl, "RelativePath").toString();
            // The Path column, filter and sort key: "<folder>/<relative path>", backslashes as slashes, the folder without
            // its trailing slashes and the relative path without its leading ones (empty folder when there's no Config).
            std::string folder = where == paths.end() ? std::string() : loom::base::replaceAll(where->second.first, "\\", "/");
            while (!folder.empty() && folder.back() == '/')
                folder.pop_back();
            std::string relSlash = loom::base::replaceAll(rel, "\\", "/");
            while (!relSlash.empty() && relSlash.front() == '/')
                relSlash.erase(relSlash.begin());
            rows.push_back(Json::object({{"storage", name == names.end() ? std::string() : name->second},
                                         {"path", rel},
                                         {"fullPath", folder + "/" + relSlash},
                                         {"storageLocation", where == paths.end() ? std::string()
                                                             : !where->second.first.empty() ? where->second.first : where->second.second},
                                         {"reason", mapValue(m, "Reason").toString()},
                                         {"size", size.isValid() ? Json(size.toLongLong()) : Json(nullptr)},
                                         {"sizeText", size.isValid() ? formatFileSize(size.toLongLong()) : std::string()},
                                         {"createdMs", ticksToMs(mapValue(m, "CreationTime"))},
                                         {"modifiedMs", ticksToMs(mapValue(m, "ModificationTime"))},
                                         {"createdText", dotnetDateTimeText(mapValue(m, "CreationTime"))},
                                         {"modifiedText", dotnetDateTimeText(mapValue(m, "ModificationTime"))}}));
        }
        m_maintenance["skipped"] = rows;
        publishLibraryMaintenance();
    }, 60000);
}

void LiveSource2::loadImportSettings()
{
    const Call c = calls::libraryGetSettingsInfo();
    const auto alive = m_life.guard();
    m_session->call(m_session->serviceOid("Library"), c.service, c.method, c.types, c.args, [this, alive](const CallResult &r) {
        if (!alive || !r.success)
            return;
        ValueMap m = m_session->graph().decodeReturnValue(r.payload).toMap();
        m.erase("$type");
        m_maintenance["import"] = Value(std::move(m)).toJson();
        publishLibraryMaintenance();
    }, 20000);
}

// ---- zone settings and device setup -----------------------------------------------------------------------

void LiveSource2::publishZoneSetup()
{
    const RoonObject *zone = internalZone();
    // A Device Setup opened from Settings > Audio (zoneSetupBeginDevice) publishes without a selected zone too.
    if (!zone && !(m_session && m_setupEndpoint)) {
        m_roon.setZoneSetup(Json::object());
        return;
    }
    const ObjectGraph &g = m_session->graph();
    Json endpoints = Json::array();
    for (const RoonObject *e : g.resolveItems(zone ? g.object(zone->ref("Endpoints")) : nullptr)) {
        const RoonObject *dev = g.object(e->ref("Device"));
        endpoints.push_back(Json::object({
            {"oid", std::to_string(e->oid)},
            {"name", e->str("Name")},
            {"available", e->field("IsAvailable").toBool()},
            {"deviceOid", std::to_string(dev ? dev->oid : 0)},
            {"deviceType", dev ? lastSection(dev->typeName) : std::string()},
            {"product", productMap(g, e->ref("Product"))},
            {"bridgeProduct", productMap(g, e->ref("BridgeProduct"))},
            {"productState", dev ? dev->str("ProductState") : std::string()},
            {"supportsAutoSleep", e->field("SupportsAutoSleep").toBool()},
            {"autoSleepEnabled", e->field("IsAutoSleepEnabled").toBool()},
            {"supportsStandby", e->field("SupportsStandby").toBool()},
            {"isStandby", e->field("IsStandby").toBool()},
            {"supportsVolumeLimits", e->field("SupportsVolumeLimits").toBool()},
            {"volumeHardLimitMin", e->field("VolumeHardLimitMin").toDouble()},
            {"volumeHardLimitMax", e->field("VolumeHardLimitMax").toDouble()},
            {"volumeSoftLimit", e->field("VolumeSoftLimit").toDouble()},
            {"minVolume", e->field("MinVolumeDouble").toDouble()},
            {"maxVolume", e->field("MaxVolumeDouble").toDouble()},
        }));
    }
    Json setup = Json::object({{"active", m_setupOid != 0}, {"kind", m_setupKind},
                               {"endpoint", std::to_string(m_setupEndpoint)}, {"error", m_setupError}});
    if (const RoonObject *s = m_setupOid ? g.object(m_setupOid) : nullptr) {
        auto b = [&](const char *f) { return s->field(f).toBool(); };
        setup["loaded"] = s->loaded;
        setup["hasUnsavedChanges"] = b("HasUnsavedChanges");
        Json values = Json::array();
        for (const Value &v : intsOf(g, s->ref("SupportedAutoSleepSecondsValues")))
            values.push_back(v.toJson());
        setup["autoStandby"] = Json::object({
            {"supported", b("SupportsAutoSleepSeconds")},
            {"values", values},
            {"seconds", nullableInt(s, "AutoSleepSeconds")}});
        // "Reset" (device_setup.volume_limits_reset) is sensitive while the hard limits are not the device's own range.
        const RoonObject *ep = g.object(m_setupEndpoint);
        const double devMin = ep ? ep->field("MinVolumeDouble").toDouble() : 0, devMax = ep ? ep->field("MaxVolumeDouble").toDouble() : 0;
        setup["volumeLimits"] = Json::object({
            {"supported", b("SupportsVolumeLimits")},
            {"hardMin", s->field("VolumeHardLimitMin").toDouble()},
            {"hardMax", s->field("VolumeHardLimitMax").toDouble()},
            {"soft", s->field("VolumeSoftLimit").toDouble()},
            {"canReset", ep && (s->field("VolumeHardLimitMin").toDouble() != devMin || s->field("VolumeHardLimitMax").toDouble() != devMax)}});
        const RoonObject *setupDev = g.object(s->ref("Device"));
        setup["device"] = Json::object({
            {"supportsProduct", b("SupportsProduct")}, {"product", productMap(g, s->ref("Product"))},
            {"supportsBridgedProduct", b("SupportsBridgedProduct")}, {"bridgedProduct", productMap(g, s->ref("BridgedProduct"))},
            {"supportsIsPrivate", b("SupportsIsPrivate")}, {"isPrivate", b("IsPrivate")},
            // Device Setup (dialog_audio_device_setup): the device's name and type, then every field Roon shows, in
            // its order with its labels and options (LiveDeviceSetup2.cpp); edit one with zoneSetupSet {field, value}.
            {"deviceOid", std::to_string(setupDev ? setupDev->oid : 0)},
            {"deviceType", setupDev ? lastSection(setupDev->typeName) : std::string()},
            {"deviceName", setupDev ? setupDev->str("Name") : std::string()},
            {"bridgedDeviceName", setupDev ? setupDev->str("BridgedDeviceName") : std::string()},
            {"productState", setupDev ? setupDev->str("ProductState") : std::string()},
            {"bridgedProductState", setupDev ? setupDev->str("BridgedProductState") : std::string()},
            {"fields", deviceSetupFieldsJson(s)}});
    }
    // Zone::Name is empty while the zone keeps its default name; Roon then shows the name made from
    // its outputs, which is the selected zone's display name (zoneSetup follows the selected zone).
    std::string zoneName = zone ? zone->str("Name") : std::string();
    if (zone && zoneName.empty())
        zoneName = loom::base::jstr(m_state.currentZone(), "name");
    Json out = Json::object({
        {"zone", Json::object({{"oid", std::to_string(zone ? zone->oid : 0)}, {"name", zoneName},
                               {"iconKey", zone ? zone->str("IconKey") : std::string()}})},
        {"endpoints", endpoints}, {"setup", setup}, {"products", m_products}});
    if (!m_vendors.empty())
        out["vendors"] = m_vendors;   // the device picker's vendor grid (zoneSetupVendors)
    m_roon.setZoneSetup(out);
}

void LiveSource2::beginZoneSetup(uint64_t endpoint, const std::string &kind)
{
    const ObjectGraph &g = m_session->graph();
    const RoonObject *e = g.object(endpoint);
    const RoonObject *dev = e && endsWithStr(e->typeName, ".Endpoint") ? g.object(e->ref("Device")) : nullptr;
    if (!dev || !(kind == "autoStandby" || kind == "volumeLimits" || kind == "device"))
        return;
    endZoneSetup(false);   // also invalidates a BeginSetup that is still on its way
    const int seq = m_setupSeq;
    m_setupEndpoint = endpoint;
    m_setupKind = kind;
    m_setupZone = m_state.chosenZoneId();
    m_setupError.clear();
    // The device object's own type picks the BeginSetup overload ("RaatAudioDevice", "SonosAudioDevice", ...). The
    // Auto standby and Volume limits popups avoid disruption (begin_setup_avoid_disruption); the full Device Setup dialog
    // calls the plain BeginSetup(ResultCallback<AudioDeviceSetup>) (brooexposure_BROKERAudioDevice.method_begin_setup).
    const Call c = kind == "device" ? calls::beginSetupPlain(lastSection(dev->typeName))
                                    : calls::beginSetup(m_session->remoting(), lastSection(dev->typeName), true);
    const auto alive = m_life.guard();
    m_session->call(dev->oid, c.service, c.method, c.types, c.args, [this, alive, seq](const CallResult &r) {
        if (!alive || !m_session)
            return;
        const Value v = r.success ? m_session->graph().decodeReturnValue(r.payload) : Value();
        const uint64_t oid = v.isRef() ? v.refOid() : 0;
        if (seq != m_setupSeq) {   // cancelled, or another zone / device picked meanwhile: close what the Core opened
            if (oid) {
                const Call ab = calls::setupAbort();
                m_session->call(oid, ab.service, ab.method, ab.types, ab.args, [](const CallResult &) {}, 20000);
            }
            return;
        }
        if (!oid) {
            m_setupError = r.status.empty() ? std::string("Failed") : r.status;
            m_setupEndpoint = 0;
            m_setupKind.clear();
            m_roon.notify(std::format("Roon couldn't open the device settings ({}).", r.status));
        } else {
            m_session->retain(oid);
            m_setupOid = oid;
        }
        publishZoneSetup();
    }, 20000);
    publishZoneSetup();
}

void LiveSource2::endZoneSetup(bool commit)
{
    ++m_setupSeq;
    const uint64_t oid = std::exchange(m_setupOid, uint64_t(0));
    m_setupEndpoint = 0;
    m_setupKind.clear();
    if (!oid || !m_session)
        return;
    const Call c = commit ? calls::setupCommit() : calls::setupAbort();
    const auto alive = m_life.guard();
    m_session->call(oid, c.service, c.method, c.types, c.args, [this, alive, oid, commit](const CallResult &r) {
        if (!alive || !m_session)
            return;
        m_session->release(oid);
        // A Squeezebox device puts its old settings back and never answers (SqueezeboxDevice.AbortImp): no answer to Abort isn't a failure.
        if (!r.success && (commit || !r.transportError))
            m_roon.notify(commit ? std::format("Roon couldn't save the device settings ({}).", r.status)
                                 : std::format("Roon couldn't close the device settings ({}).", r.status));
    }, 20000);
    publishZoneSetup();
}

void LiveSource2::resetGapState()
{
    // These oids went with the session: never release or call them on the next one.
    closeYearOnRecord();
    m_editHeld.clear();
    m_npEssentials.reset();   // Now Playing's bio performers and the Essentials deck (LiveNpEssentials2.cpp)
    m_editLayers = Json::object();
    m_editInfoRaw.clear();
    m_editOid = 0;
    m_editKind.clear();
    m_setupOid = 0;
    m_setupEndpoint = 0;
    m_setupKind.clear();
    m_productHeld.clear();
    m_products = Json::array();
    m_vendorHeld.clear();
    m_vendors = Json::array();
    m_raatRefreshing.clear();
    m_airplayPinStarted.clear();
    m_arcTesting = false;
    m_arcTestStatus.clear();
    m_deleteBackupStatus = 0;
    m_deleteBackupDone = false;
    m_deleteBackupResult.clear();
    m_extSettingsFor = 0;
    m_extSettingsObject = 0;
    m_extSettings = Json::object();
    m_suggestHeld.clear();
    m_waveList = 0;
    m_waveCount = -1;
    m_extrasKey.clear();
    m_backupItems = Json::array();
    m_backupItemsState.clear();
    m_backupItemsText.clear();
    m_backupItemsFor = 0;
    m_maintenance = Json::object();
    m_stationHeld.clear();
    m_stationReceived.clear();
    m_liveRadio = Json::object();
    m_extras = Json::object();
    // Round 3 (LiveViews.cpp / LiveMore.cpp): everything held on the old session.
    m_viewHeld.clear();
    m_tagTargets.clear();
    m_tagTarget = 0;
    m_tagTargetKind.clear();
    m_alertToasts.clear();
    m_discoverOid = 0;
    m_statsMoreOid = 0;
    m_exportHeld.clear();
    ++m_discoverSeq;
    ++m_statsMoreSeq;
    ++m_exportSeq;
    m_focusInfoKind = "Album";
    ++m_setupSeq;
    ++m_suggestSeq;
    ++m_editSeq;
    // What these props showed belonged to the old session.
    m_roon.setEditInfo(Json::object());
    m_roon.setServerSettings(Json::object());
    m_roon.setBackups(Json::object());
    m_roon.setLibraryMaintenance(Json::object());
    m_roon.setServiceLogins(Json::object());
    m_roon.setZoneSetup(Json::object());
    m_roon.setSearchSuggest(Json::object());
    m_roon.setWaveform(Json::object());
    m_roon.setArtistExtras(Json::object());
    m_roon.setLiveRadio(Json::object());
    resetShellState();   // batches 7, 11, 13 (LiveShell2.cpp)
}

bool LiveSource2::handleCoreSettingsCommand(const std::string &command, const Json &args)
{
    using loom::base::jbool;
    using loom::base::jboolOr;
    using loom::base::jdouble;
    using loom::base::jget;
    using loom::base::jhas;
    using loom::base::jint;
    using loom::base::jstr;
    using loom::base::juint64;
    using loom::base::trimmed;

    static const std::set<std::string> mine{
        "coreLoad", "coreSetMachineName", "coreSetEnableSqueezebox", "coreSetEnableServer",
        "coreSetUpdateMode", "coreSetSongcastSubnet", "coreAddHqPlayer",
        "backupsFind", "backupNowAutomatic", "backupNowManual",
        "maintenanceLoad", "libraryCleanUp", "skippedFilesLoad", "skippedFilesExport", "analysisSet",
        "importSettingsLoad", "importSettingsSet",
        "zoneIcon", "zoneSetupLoad", "zoneSetupBegin", "zoneSetupAutoStandby",
        "zoneSetupVolumeLimits", "zoneSetupProducts", "zoneSetupIdentify",
        "zoneSetupSave", "zoneSetupCancel", "pauseAllZones", "muteAll", "zoneSetupVolumeLimitsReset",
    };
    if (!mine.contains(command))
        return false;
    if (!m_session || m_session->state() != Session::State::Ready)
        return true;
    const ObjectGraph &g = m_session->graph();
    const RoonObject *broker = g.object(m_session->serviceOid("Broker"));
    const uint64_t settings = broker ? broker->ref("Settings") : 0;
    const uint64_t transport = broker ? broker->ref("Transport") : 0;
    const uint64_t backups = broker ? broker->ref("Backups") : 0;
    const uint64_t library = m_session->serviceOid("Library");
    const auto alive = m_life.guard();
    // Send one call on `target`; failures become a message, success republishes.
    auto send = [&](uint64_t target, const Call &c, const std::string &failed, const std::string &ok = std::string()) {
        if (!target)
            return;
        if (!c.reply) {
            m_session->callNoReply(target, c.service, c.method, c.types, c.args);
            m_coreSettingsTimer.start();
            return;
        }
        m_session->call(target, c.service, c.method, c.types, c.args, [this, alive, failed, ok](const CallResult &r) {
            if (!alive)
                return;
            if (!r.success)
                m_roon.notify(loom::base::replaceAll(failed, "%1", r.status));   // QString::arg(status)
            else if (!ok.empty())
                m_roon.notify(ok);
            m_coreSettingsTimer.start();
        }, 30000);
    };
    auto settingsOf = [&](const char *f) { const RoonObject *s = g.object(settings); return s && s->field(f).toBool(); };

    if (command == "coreLoad") {
        publishServerSettings();
        publishServiceLogins();
        publishBackups();
        loadMaintenance();
        publishLibraryMaintenance();
    } else if (command == "coreSetMachineName") {
        const std::string name = trimmed(jstr(args, "name"));
        if (!name.empty())
            send(settings, calls::settingsSetMachineName(name), "Roon couldn't rename the server (%1).");
    } else if (command == "coreSetEnableSqueezebox") {
        if (settingsOf("EnableSqueezeboxSupported"))
            send(settings, calls::settingsSetEnableSqueezebox(jbool(args, "on")), {});
    } else if (command == "coreSetEnableServer") {
        // "Accept connections from remotes": turning it off can cut off the remote this daemon is, so frontends confirm first.
        if (settingsOf("EnableServerSupported"))
            send(settings, calls::settingsSetEnableServer(jbool(args, "on")), {});
    } else if (command == "coreSetUpdateMode") {
        const std::string vs = jstr(args, "mode");
        const std::vector<std::string> names{"AutoCompatible", "AutoAlways", "AskAlways"};
        const auto found = std::find(names.begin(), names.end(), vs);
        const int mode = found != names.end() ? int(found - names.begin()) : jint(args, "mode");
        if (settingsOf("UpdatesSupported") && mode >= 0 && mode < 3)
            send(settings, calls::settingsSetUpdateMode(mode), "Roon couldn't change the update setting (%1).");
    } else if (command == "coreSetSongcastSubnet") {
        send(transport, calls::transportSetSongcastSubnet(trimmed(jstr(args, "subnet"))),
             "Roon couldn't set the subnet (%1).");
    } else if (command == "coreAddHqPlayer") {
        const std::string host = trimmed(jstr(args, "host"));
        const RoonObject *t = g.object(transport);
        if (!host.empty() && t && t->field("SupportsAddHQPlayerAudioDevice").toBool())
            send(transport, calls::transportAddHQPlayer(host), "Failed to add HQPlayer (%1).", "HQPlayer added!");
    } else if (command == "backupsFind") {
        loadBackupItems(juint64(args, "location"));
    } else if (command == "backupNowAutomatic") {
        // A scheduled backup's own destination.
        const RoonObject *d = g.object(juint64(args, "oid"));
        if (d && endsWithStr(d->typeName, ".AutomaticBackupDestination"))
            send(backups, calls::backupsStartAutomaticNow(d->oid), {});
    } else if (command == "backupNowManual") {
        // A folder from the storage picker (storageDrives / storageEntries): Roon's "Manual backup" > Start.
        const RoonObject *e = g.object(juint64(args, "entry"));
        if (e && endsWithStr(e->typeName, ".FileSystemEntry") && e->field("IsDirectory").toBool())
            send(backups, calls::backupsStartImmediateNow(e->oid), {});
    } else if (command == "maintenanceLoad") {
        loadMaintenance();
    } else if (command == "libraryCleanUp") {
        const bool all = !jhas(args, "deleted") && !jhas(args, "unconfigured") && !jhas(args, "disabled");
        const Call c = calls::libraryPerformMaintenance(m_session->remoting(), all || jbool(args, "deleted"),
                                                        all || jbool(args, "unconfigured"), all || jbool(args, "disabled"));
        m_session->call(library, c.service, c.method, c.types, c.args, [this, alive](const CallResult &r) {
            if (!alive)
                return;
            if (!r.success)
                m_roon.notify(std::format("Roon couldn't clean up the library ({}).", r.status));
            loadMaintenance();
        }, 120000);
    } else if (command == "skippedFilesLoad") {
        loadSkippedFiles();
    } else if (command == "skippedFilesExport") {
        exportSkippedFilesXlsx(m_roon.props(), jget(m_maintenance, "skipped"), args);
    } else if (command == "analysisSet") {
        const std::vector<std::string> speeds{"Off", "Normal", "Fast", "Scheduled"};
        auto speedOf = [&](const char *k) {
            const std::string vs = jstr(args, k);
            const auto found = std::find(speeds.begin(), speeds.end(), vs);
            return found != speeds.end() ? int(found - speeds.begin()) : jint(args, k);
        };
        if (jhas(args, "speed"))
            send(settings, calls::settingsSetAnalysisSpeed(speedOf("speed")), {});
        if (jhas(args, "onDemand"))
            send(settings, calls::settingsSetOnDemandAnalysisSpeed(speedOf("onDemand")), {});
        if (jhas(args, "parallel"))
            send(settings, calls::settingsSetParallelAnalysis(std::max(1, jint(args, "parallel"))), {});
        if (jhas(args, "scheduleStart") || jhas(args, "scheduleEnd")) {
            const RoonObject *s = g.object(settings);
            // args.value(key, default).toInt(): the default only when the key is missing.
            const int start = jhas(args, "scheduleStart") ? jint(args, "scheduleStart")
                                                          : (s ? s->field("BackgroundWorkScheduledStartSecondsAfterMidnight").toInt() : 0);
            const int end = jhas(args, "scheduleEnd") ? jint(args, "scheduleEnd")
                                                      : (s ? s->field("BackgroundWorkScheduledEndSecondsAfterMidnight").toInt() : 0);
            send(settings, calls::settingsSetBackgroundWorkSchedule(start, end), {});
        }
        if (jhas(args, "scheduleDisabled"))
            send(settings, calls::settingsSetBackgroundWorkSchedulingDisabled(jbool(args, "scheduleDisabled")), {});
    } else if (command == "importSettingsLoad") {
        loadImportSettings();
    } else if (command == "importSettingsSet") {
        const Json changes = asObject(jget(args, "changes"));
        if (changes.empty())
            return true;
        const Call c = calls::libraryEditSettings(m_session->remoting(), changes);
        m_session->call(library, c.service, c.method, c.types, c.args, [this, alive](const CallResult &r) {
            if (!alive)
                return;
            if (!r.success)
                m_roon.notify(std::format("Roon couldn't save the import settings ({}).", r.status));
            loadImportSettings();
        }, 30000);
    } else if (command == "zoneIcon") {
        if (const RoonObject *z = internalZone(); z && !jstr(args, "key").empty())
            send(z->oid, calls::zoneSetIconKey(jstr(args, "key")), "Roon couldn't change the zone icon (%1).");
    } else if (command == "zoneSetupLoad") {
        publishZoneSetup();
    } else if (command == "zoneSetupBegin") {
        beginZoneSetup(juint64(args, "endpoint"), jstr(args, "kind"));
    } else if (command == "zoneSetupAutoStandby") {
        // seconds from setup.autoStandby.values, null = "Never".
        if (m_setupOid) {
            std::optional<int> secs;
            if (jhas(args, "seconds") && !jget(args, "seconds").is_null())
                secs = jint(args, "seconds");
            send(m_setupOid, calls::setupSetAutoSleep(secs), "Roon couldn't set auto standby (%1).");
        }
    } else if (command == "zoneSetupVolumeLimits") {
        if (m_setupOid) {
            auto opt = [&](const char *k) -> std::optional<double> {
                return jhas(args, k) && !jget(args, k).is_null() ? std::optional<double>(jdouble(args, k)) : std::nullopt;
            };
            send(m_setupOid, calls::setupSetVolumeLimits(opt("hardMin"), opt("hardMax"), opt("soft")), "Roon couldn't set the volume limits (%1).");
        }
    } else if (command == "zoneSetupProducts") {
        // Identify this device: DeviceDb::GetProducts, then zoneSetupIdentify {product} picks one. {filter, vendor?,
        // device?, bridged?}: a vendor's page (RequireVendors) and the auto-detected matches for a device ("Possible
        // matches"), as dialog_device_picker asks (settings_audio.broo:280-298).
        const RoonObject *t = g.object(transport);
        const uint64_t deviceDb = t ? t->ref("DeviceDb") : 0;
        if (!deviceDb)
            return true;
        const RoonObject *vendor = g.object(juint64(args, "vendor"));
        const RoonObject *autodetect = g.object(juint64(args, "device"));
        const Call c = calls::deviceDbGetProductsBy(m_session->remoting(), trimmed(jstr(args, "filter")),
                                                    autodetect && endsWithStr(autodetect->typeName, "AudioDevice") ? autodetect->oid : 0,
                                                    jbool(args, "bridged"),
                                                    vendor && endsWithStr(vendor->typeName, ".Vendor") ? vendor->oid : 0);
        m_session->call(deviceDb, c.service, c.method, c.types, c.args, [this, alive](const CallResult &r) {
            if (!alive)
                return;
            const Value v = r.success ? m_session->graph().decodeReturnValue(r.payload) : Value();
            const uint64_t list = v.isRef() ? v.refOid() : 0;
            std::vector<uint64_t> held;
            held.swap(m_productHeld);   // std::exchange(m_productHeld, {})
            for (uint64_t o : held)
                m_session->release(o);
            if (!list) {
                m_products = Json::array();
                publishZoneSetup();
                return;
            }
            m_session->retain(list);
            m_productHeld.push_back(list);
            untilComplete([this, alive, list] {
                if (!alive)
                    return true;
                const ObjectGraph &g = m_session->graph();
                Json rows = Json::array();
                bool complete = g.object(list) != nullptr;
                for (const RoonObject *p : g.resolveItems(g.object(list))) {
                    if (p->str("FriendlyName").empty()) {
                        complete = false;
                        continue;
                    }
                    rows.push_back(productMap(g, p->oid));
                    if (rows.size() >= 200)
                        break;
                }
                m_products = rows;
                publishZoneSetup();
                return complete;
            }, 10);
        }, 20000);
    } else if (command == "zoneSetupIdentify") {
        // product null: the picker's "Clear" under "Current device" (SetProduct(null)).
        const RoonObject *p = g.object(juint64(args, "product"));
        const bool clear = jhas(args, "product") && jget(args, "product").is_null();
        if (m_setupOid && m_setupKind == "device" && (clear || (p && endsWithStr(p->typeName, ".Product"))))
            send(m_setupOid, calls::setupSetProduct(clear ? 0 : p->oid), "Roon couldn't identify the device (%1).");
    } else if (command == "zoneSetupVolumeLimitsReset") {
        // "Reset" (device_setup.volume_limits_reset): the device's own range, the comfort limit at its maximum.
        const RoonObject *ep = g.object(m_setupEndpoint);
        if (m_setupOid && ep)
            send(m_setupOid, calls::setupSetVolumeLimits(ep->field("MinVolumeDouble").toDouble(), ep->field("MaxVolumeDouble").toDouble(),
                                                         ep->field("MaxVolumeDouble").toDouble()),
                 "Roon couldn't set the volume limits (%1).");
    } else if (command == "zoneSetupSave") {
        endZoneSetup(true);
    } else if (command == "zoneSetupCancel") {
        endZoneSetup(false);
    } else if (command == "pauseAllZones") {
        // No broker call: Zone::Pause on every zone that can pause (Roon's zone picker footer, "Pause all").
        for (const RoonObject *z : liveZones())
            if (z->field("IsPauseAllowed").toBool())
                m_session->callNoReply(z->oid, "Zone", "Pause", {}, {});
    } else if (command == "muteAll") {
        // The volume popup's "Mute all" / "UnMute all": Endpoint::SetMute on each endpoint of the selected zone.
        const RoonObject *z = internalZone();
        const Call c = calls::endpointSetMute(jboolOr(args, "on", true));
        std::vector<const RoonObject *> endpoints;
        if (z)
            endpoints = g.resolveItems(g.object(z->ref("Endpoints")));
        for (const RoonObject *e : endpoints)
            m_session->callNoReply(e->oid, c.service, c.method, c.types, c.args);
    }
    return true;
}

} // namespace loom::daemon2
