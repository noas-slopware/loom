// LiveSource without Qt: the Settings rows that need the Core beyond LiveCoreSettings2.cpp (Roon's settings_*.broo,
// backup.broo, profiles.broo, dialog_extension_settings): the streaming service preference, legacy iTunes libraries and
// the import location, each service's streaming quality and library sync, scrobbling Live Radio, the Roon ARC port and
// connectivity test, Profile::Edit with birth date and picture, backup schedules (add / edit / remove), restoring and
// deleting a backup with their progress, an extension's settings, and the server's device info. Sign-ins stay out.
// See docs/ipc-protocol.md "Core settings".
#include "LiveSource2.h"
#include "LiveRows2.h"

#include "roon2/intern/SettingsCalls.h"
#include "roon2/intern/Session.h"
#include "roon2/intern/Wire.h"

#include "base/Strings.h"
#include "base/System.h"

#include <ctime>
#include <format>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace loom::daemon2 {

using namespace loom::intern2;
using namespace loom::daemon2::live;
using loom::base::Json;

namespace {

bool endsWith(const std::string &s, std::string_view suffix)
{
    return s.size() >= suffix.size() && s.compare(s.size() - suffix.size(), suffix.size(), suffix) == 0;
}

Json option(const Json &value, const std::string &label) { return Json::object({{"value", value}, {"label", label}}); }

int64_t msOf(const Value &v) { return v.isValid() ? loom::base::dotnetBinaryToMsSinceEpoch(v.toULongLong()) : 0; }

// A service's StreamFormat enum: names in wire order, and Roon's labels (settings.broo:5725-5793). TIDAL's labels depend
// on Tidal.TidalMaxEnabled.
struct FormatTable { std::vector<std::pair<int, const char *>> names; };
const FormatTable &formatTable(const std::string &service)
{
    static const FormatTable tidal{{{0, "HiResLossless"}, {1, "HiRes"}, {2, "Lossless"}, {3, "High"}, {4, "Low"}, {5, "None"}}};
    static const FormatTable qobuz{{{0, "STD"}, {1, "LLS"}, {2, "SMR"}, {3, "SMRP"}, {4, "None"}}};
    static const FormatTable kkbox{{{3, "FLAC_24_PLAIN"}, {2, "FLAC_16_PLAIN"}, {1, "AAC_320_PLAIN"}, {0, "NONE"}}};
    static const FormatTable nugs{{{2, "BEST"}, {1, "AAC"}, {0, "NONE"}}};
    return service == "Tidal" ? tidal : service == "Qobuz" ? qobuz : service == "KKBox" ? kkbox : nugs;
}
std::string formatName(const std::string &service, int v)
{
    for (const auto &[n, name] : formatTable(service).names)
        if (n == v)
            return name;
    return std::to_string(v);
}
int formatValue(const std::string &service, const std::string &name)
{
    for (const auto &[n, nm] : formatTable(service).names)
        if (name == nm)
            return n;
    return -1;
}
std::string formatLabel(const std::string &service, const std::string &name, bool tidalMax)
{
    if (name == "None" || name == "NONE")
        return "No stream formats available";
    if (service == "Tidal") {
        if (tidalMax) {
            if (name == "HiResLossless") return "Max";
            if (name == "Lossless") return "High";
            if (name == "High") return "Low (320 kbps)";
            if (name == "Low") return "Low (96 kbps)";
        } else {
            if (name == "HiRes") return "Master";
            if (name == "Lossless") return "HiFi";
            if (name == "High") return "High";
            if (name == "Low") return "Normal";
        }
    }
    if (name == "SMRP") return "Hi-Res 24-Bit / up to 192 kHz";
    if (name == "SMR") return "Hi-Res 24-Bit / up to 96 kHz";
    if (name == "LLS") return "CD 16-Bit / 44.1 kHz";
    if (name == "STD") return "MP3 320 kbps";
    if (name == "FLAC_24_PLAIN") return "24bit Hi-Res Quality";
    if (name == "FLAC_16_PLAIN") return "16-bit CD Quality";
    if (name == "AAC_320_PLAIN") return "320k";
    if (name == "BEST") return "Best quality available";
    return name;   // nugs "AAC"
}

// Backup and restore progress (backup.broo:79-90, 817-842).
std::string progressText(const std::string &state, const Value &percent)
{
    if (state == "Preparing") return "Preparing";
    if (state == "Copying") return percent.isValid() ? std::format("{}%", percent.toInt()) : std::string("Transferring");
    if (state == "Cancelling") return "Cancelling";
    if (state == "Restarting") return "Unstalling after network issues";
    if (state == "Cleaning") return "Cleaning up";
    if (state == "Removing") return "Removing old backups";
    if (state == "NetworkDelayed") return "Stalled due to network issues";
    if (state == "Completed") return "Completed";
    if (state == "Restoring") return "Restoring files";
    return {};
}
std::string restoreResultText(const std::string &result)
{
    if (result.empty() || result == "None") return {};
    if (result == "Canceled") return "Restore canceled";
    if (result == "Success") return "Restore successfully completed. Please relaunch to continue.";
    if (result == "NotAvailable" || result == "InvalidRoot") return "Restore failed. Please check your backup folder and try again.";
    if (result == "QuotaExceeded") return "Restore failed. Disk is full. Please free space and try again.";
    if (result == "UnexpectedError") return "Restore failed due to Unexpected error. Please try again.";
    return "Restore failed (" + result + "). Please try again.";
}

// The local UTC offset in seconds, the way brooexposure_BROKERBackups.method_add_automatic_backup_destination takes it
// (seconds rounded to whole minutes), and Roon's local -> UTC conversion.
int localToUtcSeconds(int local)
{
    const std::time_t now = std::time(nullptr);
    std::tm tm{};
    localtime_r(&now, &tm);
    const long offset = (tm.tm_gmtoff / 60) * 60;
    int utc = int((local - offset) % 86400);
    if (utc < 0)
        utc += 86400;
    return utc;
}

const char *serviceTypeFor(const std::string &id)
{
    return id == "tidal" ? "Tidal" : id == "qobuz" ? "Qobuz" : id == "kkbox" ? "KKBox" : id == "nugs" ? "Nugs" : "";
}

} // namespace

// serverSettings additions: streaming {supported, value, options}, server {serialNumber, vendorVersion, ipAddress},
// arc {testing, testStatus}.
void LiveSource2::decorateServerSettings(Json &out) const
{
    if (!m_session || m_session->state() != Session::State::Ready || !out.is_object())
        return;
    const ObjectGraph &g = m_session->graph();
    const RoonObject *broker = g.object(m_session->serviceOid("Broker"));
    const RoonObject *lib = g.object(m_session->serviceOid("Library"));
    // Settings > General "Streaming content preferences" (ST-32): with V2 support and a signed-in service.
    Json streaming = Json::object();
    Json options = Json::array();
    options.push_back(option("None", "No preference"));
    bool anyService = false;
    for (const auto &[type, value, label] : {std::tuple{"Tidal", "Tidal", "Prefer TIDAL"}, std::tuple{"Qobuz", "Qobuz", "Prefer Qobuz"},
                                             std::tuple{"KKBox", "KKBox", "Prefer KKBOX"}}) {
        const RoonObject *svc = g.first(type);
        if (svc && svc->field("LoginStatus").toInt() == 4) {   // LoginSucceeded
            options.push_back(option(value, label));
            anyService = true;
        }
    }
    const Value pref = lib ? lib->field("PreferredStreamingService") : Value();
    const int p = pref.isValid() ? pref.toInt() : 0x10;
    streaming["supported"] = lib && lib->field("IsStreamingContentPreferencesSupportedV2").toBool() && anyService;
    streaming["value"] = p == 0x80 ? "Tidal" : p == 0x100 ? "Qobuz" : p == 0x800 ? "KKBox" : "None";
    streaming["options"] = options;
    out["streaming"] = streaming;
    // Device info (ST-203): what the Broker has beyond the Server card.
    if (out.contains("server") && broker) {
        out["server"]["serialNumber"] = broker->str("HardwareSerialNumber");
        out["server"]["vendorVersion"] = broker->str("VendorSoftwareDisplayVersion");
        out["server"]["ipAddress"] = m_core.host;
        // "OS version": RemoteBroker.OSVersion is the Core's SOOD `os_version` (DistributedBroker discovery).
        out["server"]["osVersion"] = loom::base::jstr(loom::base::jget(m_core.props, "os_version"));
    }
    if (out.contains("arc")) {
        out["arc"]["testing"] = m_arcTesting;
        out["arc"]["testStatus"] = m_arcTestStatus;
    }
}

// serviceLogins additions per row: streamingQuality, librarySync, scrobbleRadio, upgradeText, connectedTo, profileName.
void LiveSource2::decorateServiceLogins(Json &rows) const
{
    if (!m_session || !rows.is_array())
        return;
    const ObjectGraph &g = m_session->graph();
    const RoonObject *profile = g.object(profileObjectOid());
    const RoonObject *broker = g.object(m_session->serviceOid("Broker"));
    const RoonObject *bgwork = broker ? g.object(broker->ref("BackgroundWork")) : nullptr;
    const RoonObject *tidal = g.first("Tidal");
    for (Json &row : rows) {
        const std::string id = loom::base::jstr(row, "id");
        const bool scrobbler = id == "lastfm" || id == "listenbrainz";
        row["connectedTo"] = scrobbler ? "profile" : "server";
        if (scrobbler) {
            row["profileName"] = profile ? profile->str("Name") : std::string();
            row["scrobbleRadio"] = profile && profile->field(id == "lastfm" ? "ScrobbleRadioTracksLastFm" : "ScrobbleRadioTracksListenBrainz").toBool();
            continue;
        }
        const std::string type = serviceTypeFor(id);
        const RoonObject *svc = type.empty() ? nullptr : g.first(type);
        if (!svc)
            continue;
        if (loom::base::jstr(row, "status") == "InvalidSubscription")
            row["upgradeText"] = std::format("Upgrade your {} account", loom::base::jstr(row, "name"));
        // Streaming quality (ST-72): only signed in and with SupportsDesiredStreamFormat.
        Json quality = Json::object();
        const bool tidalMax = tidal && tidal->field("TidalMaxEnabled").toBool();
        Json opts = Json::array();
        if (const RoonObject *l = g.object(svc->ref("AvailableDesiredStreamFormat")))
            for (const Value &v : l->items)
                if (!v.isRef()) {
                    const std::string n = formatName(type, v.toInt());
                    if (n != "None" && n != "NONE")
                        opts.push_back(option(n, formatLabel(type, n, tidalMax)));
                }
        quality["supported"] = svc->field("LoginStatus").toInt() == 4 && svc->field("SupportsDesiredStreamFormat").toBool();
        quality["value"] = formatName(type, svc->field("DesiredStreamFormat").toInt());
        quality["options"] = opts;
        quality["emptyText"] = opts.empty() ? std::string("No stream formats available") : std::string();
        row["streamingQuality"] = quality;
        // Library sync (TIDAL, Qobuz, KKBOX): BackgroundWork.<Svc>LibrarySync.
        if (type != "Nugs") {
            const RoonObject *sync = bgwork ? g.object(bgwork->ref(type + "LibrarySync")) : nullptr;
            const bool working = sync && sync->field("IsWorking").toBool();
            row["librarySync"] = Json::object({{"supported", svc->field("LoginStatus").toInt() == 4},
                                               {"syncing", working},
                                               {"lastSyncMs", sync ? msOf(sync->field("LastSyncTime")) : int64_t(0)},
                                               {"text", working ? std::string("Syncing library now") : std::string()}});
        }
    }
}

// backups additions: restoreSupported, restore {text, resultText}, deleting {state, percent, text, stalled}.
void LiveSource2::decorateBackups(Json &out) const
{
    if (!m_session || !out.is_object())
        return;
    const ObjectGraph &g = m_session->graph();
    const RoonObject *broker = g.object(m_session->serviceOid("Broker"));
    const RoonObject *bk = broker ? g.object(broker->ref("Backups")) : nullptr;
    out["restoreSupported"] = bk && bk->field("IsRestoreBackup2Supported").toBool();
    if (const RoonObject *rs = bk ? g.object(bk->ref("RestoreProgress")) : nullptr; rs && out.contains("restore")) {
        out["restore"]["text"] = progressText(rs->str("ProgressState"), rs->field("ProgressPercent"));
        out["restore"]["resultText"] = restoreResultText(rs->str("ResultStatus"));
    }
    if (const RoonObject *st = m_deleteBackupStatus ? g.object(m_deleteBackupStatus) : nullptr) {
        const std::string state = st->str("ProgressState");
        // dialog_delete_backup: "Locating Selected backup Files" until the files are being removed, then "Deleting
        // selected backup files"; "Stalled due to network issues" with Retry while NetworkDelayed. The script flips its
        // `deleting` flag in a progress callback the outline doesn't show: past Preparing is inferred.
        const bool deleting = !state.empty() && state != "Preparing" && state != "NetworkDelayed";
        out["deleting"] = Json::object({{"state", state},
                                        {"percent", st->field("ProgressPercent").isValid() ? Json(st->field("ProgressPercent").toInt()) : Json(nullptr)},
                                        {"stalled", state == "NetworkDelayed"},
                                        {"done", m_deleteBackupDone},
                                        {"result", m_deleteBackupResult},
                                        {"text", state == "NetworkDelayed" ? std::string("Stalled due to network issues")
                                                 : deleting ? std::string("Deleting selected backup files")
                                                            : std::string("Locating Selected backup Files")}});
    } else if (!m_deleteBackupResult.empty()) {
        out["deleting"] = Json::object({{"done", true}, {"result", m_deleteBackupResult}});
    }
}

// storage additions: itunes {supported, defaultPath, locations}, importLocations, importLocation.
void LiveSource2::decorateStorage(Json &out) const
{
    if (!m_session || m_session->state() != Session::State::Ready || !out.is_object())
        return;
    const ObjectGraph &g = m_session->graph();
    const RoonObject *broker = g.object(m_session->serviceOid("Broker"));
    const RoonObject *locs = broker ? g.object(broker->ref("Locations")) : nullptr;
    if (!locs)
        return;
    // "iTunes Libraries (Roon 1.2 and older)" (ST-52): LocationCategory ITunes (300) while IsITunesSupported. Remove
    // with storageRemove after win_confirm_legacy_itunes_remove.
    Json itunes = Json::array();
    for (const RoonObject *l : g.resolveItems(g.object(locs->ref("Locations")))) {
        if (l->field("Category").toInt() != 300)
            continue;
        itunes.push_back(Json::object({{"oid", std::to_string(l->oid)},
                                       {"name", l->str("DisplayName").empty() ? l->str("Name") : l->str("DisplayName")},
                                       {"isOnline", l->field("IsOnline").toBool()},
                                       {"isEnabled", l->field("IsEnabled").toBool()},
                                       {"offlineReason", l->str("OfflineReason")},
                                       {"canRemove", l->field("SupportsRemove").toBool()}}));
    }
    out["itunes"] = Json::object({{"supported", locs->field("IsITunesSupported").toBool()},
                                  {"defaultPath", locs->str("ITunesDefaultLibraryPath")},
                                  {"locations", itunes}});
    // The import location picker (ST-64 / ST-65): Locations.ImportLocations, "<N> GB free", the current one.
    Json imports = Json::array();
    const uint64_t current = locs->ref("ImportLocation");
    bool currentListed = false;
    for (const RoonObject *l : g.resolveItems(g.object(locs->ref("ImportLocations")))) {
        const RoonObject *info = g.object(l->ref("ImportInfo"));
        const int freeMb = info ? info->field("FreeSpaceMb").toInt() : 0;
        currentListed = currentListed || l->oid == current;
        imports.push_back(Json::object({{"oid", std::to_string(l->oid)},
                                        {"name", l->str("DisplayName").empty() ? l->str("Name") : l->str("DisplayName")},
                                        {"isOnline", l->field("IsOnline").toBool()},
                                        {"offlineReason", l->str("OfflineReason")},
                                        {"freeMb", freeMb},
                                        {"freeText", std::format("{} GB free", freeMb / 1024)},
                                        {"current", l->oid == current}}));
    }
    out["importLocations"] = imports;
    out["importLocation"] = current ? std::to_string(current) : std::string();
    out["importLocationMissingText"] = current && !currentListed ? std::string("The current import location is not available. Please select another.")
                                                                 : std::string();
}

bool LiveSource2::handleSettingsMoreCommand(const std::string &command, const Json &args)
{
    using loom::base::jbool;
    using loom::base::jget;
    using loom::base::jhas;
    using loom::base::jint;
    using loom::base::jstr;
    using loom::base::juint64;
    using loom::base::trimmed;
    static const std::set<std::string> mine{
        "corePreferredStreamingService", "storageSetImportLocation", "serviceSetStreamQuality", "serviceSyncLibrary",
        "profileScrobbleRadio", "arcTestConnectivity", "arcSetPort", "editProfile", "backupScheduleAdd",
        "backupScheduleEdit", "backupScheduleRemove", "backupDelete", "backupDeleteCancel", "backupDeleteRetry",
        "backupDeleteClose", "backupRestore", "backupRestoreClear", "extensionSettingsOpen", "extensionSettingsSave",
        "extensionSettingsButton", "extensionSettingsClose",
    };
    if (!mine.contains(command))
        return false;
    if (!m_session || m_session->state() != Session::State::Ready)
        return true;
    const ObjectGraph &g = m_session->graph();
    const RoonObject *broker = g.object(m_session->serviceOid("Broker"));
    const uint64_t backups = broker ? broker->ref("Backups") : 0;
    const uint64_t locations = broker ? broker->ref("Locations") : 0;
    const uint64_t mobile = broker ? broker->ref("Mobile") : 0;
    const auto alive = m_life.guard();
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
            if (!r.success && !failed.empty())
                m_roon.notify(loom::base::replaceAll(failed, "%1", r.status));
            else if (r.success && !ok.empty())
                m_roon.notify(ok);
            m_coreSettingsTimer.start();
            m_storageTimer.start();
        }, 30000);
    };
    auto isType = [&](const RoonObject *o, std::string_view suffix) { return o && endsWith(o->typeName, suffix); };

    if (command == "corePreferredStreamingService") {
        const std::string v = jstr(args, "value");
        if (v == "None" || v == "Tidal" || v == "Qobuz" || v == "KKBox")
            send(m_session->serviceOid("Library"), calls::librarySetPreferredStreamingService(v),
                 "Roon couldn't change the streaming service preference (%1).");
    } else if (command == "storageSetImportLocation") {
        const RoonObject *l = g.object(juint64(args, "oid"));
        if (isType(l, ".Location"))
            send(locations, calls::locationsSetImportLocation(l->oid), {});
    } else if (command == "serviceSetStreamQuality") {
        // {id: "tidal"|"qobuz"|"kkbox"|"nugs", value: the format's name from streamingQuality.options}.
        const std::string type = serviceTypeFor(jstr(args, "id"));
        const RoonObject *svc = type.empty() ? nullptr : g.first(type);
        const int v = type.empty() ? -1 : formatValue(type, jstr(args, "value"));
        if (svc && v >= 0 && svc->field("SupportsDesiredStreamFormat").toBool())
            send(svc->oid, calls::serviceSetDesiredStreamFormat(type, v), "Roon couldn't change the streaming quality (%1).");
    } else if (command == "serviceSyncLibrary") {
        // "Sync library now" (TIDAL, Qobuz, KKBOX).
        const std::string type = serviceTypeFor(jstr(args, "id"));
        const RoonObject *svc = type.empty() || type == "Nugs" ? nullptr : g.first(type);
        if (svc)
            send(svc->oid, calls::serviceSyncLibrary(type), {});
    } else if (command == "profileScrobbleRadio") {
        // {service: "lastfm"|"listenbrainz", on}: "Scrobble tracks from Live Radio", the selected profile's.
        const std::string s = jstr(args, "service");
        if (s == "lastfm" || s == "listenbrainz")
            send(profileObjectOid(), calls::profileSetScrobbleRadio(s == "listenbrainz", jbool(args, "on")),
                 "Roon couldn't change the scrobble setting (%1).");
    } else if (command == "arcTestConnectivity") {
        // "Perform Connectivity Test": arc.testing ("Testing...") until the Core answers, then arc.testStatus.
        if (!mobile || m_arcTesting)
            return true;
        m_arcTesting = true;
        m_arcTestStatus.clear();
        m_coreSettingsTimer.start();
        const Call c = calls::mobileVerifyPortForward();
        m_session->call(mobile, c.service, c.method, c.types, c.args, [this, alive](const CallResult &r) {
            if (!alive)
                return;
            m_arcTesting = false;
            m_arcTestStatus = r.status.empty() ? (r.success ? std::string("Success") : std::string("Failed")) : r.status;
            m_coreSettingsTimer.start();
        }, 120000);
    } else if (command == "arcSetPort") {
        // {port}: null or "" = automatic ("Reset"), 0 = off, else 1024..65535 (brooexposure_BROKERMobile.TryParseInt).
        std::optional<int> port;
        const Json &p = jget(args, "port");
        if (!p.is_null() && !(p.is_string() && trimmed(jstr(p)).empty())) {
            const int v = jint(p);
            if (!(v == 0 || (v >= 1024 && v < 65536)) || (p.is_string() && !loom::base::parseInt32(trimmed(jstr(p))))) {
                m_roon.notify("Roon couldn't set the port (InvalidArgument).");
                return true;
            }
            port = v;
        }
        send(mobile, calls::mobileSetCurrentPort(port), "Roon couldn't set the port (%1).");
    } else if (command == "editProfile") {
        // {oid?, name?, birthDate? ("YYYYMMDD", "" removes), imagePath? (a local file loomd reads, sent as it is),
        // removeImage?}: win_edit_profile's Save.
        const RoonObject *prof = jhas(args, "oid") ? g.object(juint64(args, "oid")) : g.object(profileObjectOid());
        if (!isType(prof, ".Profile"))
            return true;
        calls::ProfileEditArgs e;
        if (jhas(args, "name") && trimmed(jstr(args, "name")) != prof->str("Name") && !trimmed(jstr(args, "name")).empty())
            e.name = trimmed(jstr(args, "name"));
        if (jhas(args, "birthDate")) {
            const std::string bd = trimmed(jstr(args, "birthDate"));
            if (bd.empty() && !prof->str("BirthDate").empty())
                e.birthDate = std::string();
            else if (!bd.empty() && bd != prof->str("BirthDate"))
                e.birthDate = bd;
        }
        if (jbool(args, "removeImage")) {
            e.setImage = true;
        } else if (!jstr(args, "imagePath").empty()) {
            const auto file = loom::base::readFile(jstr(args, "imagePath"));
            if (!file || file->empty()) {
                m_roon.notify("Could not load image file");
                return true;
            }
            e.setImage = true;
            e.image = *file;
        }
        if (!e.name && !e.birthDate && !e.setImage)
            return true;
        send(prof->oid, calls::profileEdit(m_session->remoting(), e), "Roon couldn't save the profile (%1).");
    } else if (command == "backupScheduleAdd" || command == "backupScheduleEdit") {
        // {oid (edit), secondsAfterMidnightLocal | secondsAfterMidnightUtc, secondsBetween, kept (2..99), location?
        // (a folder from storageDrives / storageEntries)}: dialog_edit_backup's Save.
        const RoonObject *dest = g.object(juint64(args, "oid"));
        const RoonObject *loc = g.object(juint64(args, "location"));
        const bool add = command == "backupScheduleAdd";
        if (!backups || (!add && !isType(dest, ".AutomaticBackupDestination")) || (add && !isType(loc, ".FileSystemEntry")))
            return true;
        if (loc && !isType(loc, ".FileSystemEntry"))
            return true;
        const int utc = jhas(args, "secondsAfterMidnightUtc") ? jint(args, "secondsAfterMidnightUtc")
                                                              : localToUtcSeconds(jint(args, "secondsAfterMidnightLocal"));
        const int between = jint(args, "secondsBetween");
        const int kept = jint(args, "kept");
        if (kept < 2 || kept > 99 || between <= 0) {
            m_roon.notify("Valid values are 2 - 99");
            return true;
        }
        const Call c = add ? calls::backupsAddDestination(m_session->remoting(), utc, between, kept, loc->oid)
                           : calls::backupsEditDestination(m_session->remoting(), dest->oid, utc, between, kept, loc ? loc->oid : 0);
        m_session->call(backups, c.service, c.method, c.types, c.args, [this, alive](const CallResult &r) {
            if (!alive)
                return;
            if (!r.success) {
                // dialog_edit_backup's error banner (backup.broo:646-653).
                const std::string s = r.status;
                m_roon.notify(s == "InvalidPath" ? std::string("Invalid path specified")
                              : s == "NetworkError" ? std::string("Network error: Please check your connection")
                              : s == "NetworkTimeout" ? std::string("Network time out: Please check your connection")
                              : s == "BackupAlreadyExists" ? std::string("Backup destination already exists at this directory")
                              : s == "Unauthorized" ? std::string("Failed to get authorization to access your account.")
                              : s == "TimeNotValid" ? std::string("Please enter a valid time.")
                                                    : "There was an Unexpected error: " + s);
            }
            m_coreSettingsTimer.start();
        }, 30000);
    } else if (command == "backupScheduleRemove") {
        const RoonObject *dest = g.object(juint64(args, "oid"));
        if (isType(dest, ".AutomaticBackupDestination"))
            send(backups, calls::backupsRemoveDestination(dest->oid), "Roon couldn't remove the backup destination (%1).");
    } else if (command == "backupDelete") {
        // {location, machineId, backupName}: a row of backups.items; progress in backups.deleting.
        const RoonObject *loc = g.object(juint64(args, "location"));
        if (!backups || !isType(loc, ".FileSystemEntry"))
            return true;
        if (m_deleteBackupStatus)
            m_session->release(std::exchange(m_deleteBackupStatus, uint64_t(0)));
        m_deleteBackupDone = false;
        m_deleteBackupResult.clear();
        const uint64_t location = loc->oid;
        const Call c = calls::backupsRemoveBackup(location, jstr(args, "machineId"), jstr(args, "backupName"));
        m_session->call(backups, c.service, c.method, c.types, c.args, [this, alive, location](const CallResult &r) {
            if (!alive)
                return;
            const Value v = r.success ? m_session->graph().decodeReturnValue(r.payload) : Value();
            if (v.isRef()) {
                m_deleteBackupStatus = v.refOid();
                m_session->retain(m_deleteBackupStatus);
                // BackupStatus.Done(BackupStatus, string) ends it (brooexposure_BROKERBackups.method_remove_backup's
                // donecb): deleting.done and the result string. The event's argument framing is inferred (a ref, then
                // the string); the result falls back to "Success" when it can't be read.
                const uint64_t status = m_deleteBackupStatus;
                m_sessionConns.push_back(m_session->graph().eventReceived.scoped([this, alive, status](uint64_t oid, const std::string &name,
                                                                                                    const Bytes &argBytes) {
                    if (!alive || oid != status || status != m_deleteBackupStatus || !name.ends_with("::Done"))
                        return;
                    BinaryReader rd(argBytes);
                    rd.flexLong();
                    const std::optional<std::string> res = rd.string();
                    m_deleteBackupDone = true;
                    m_deleteBackupResult = res && !res->empty() ? *res : std::string("Success");
                    if (m_backupItemsFor)
                        loadBackupItems(m_backupItemsFor);
                    m_coreSettingsTimer.start();
                }));
            } else {
                m_deleteBackupDone = true;
                m_deleteBackupResult = r.status.empty() ? std::string("Failed") : r.status;
            }
            if (m_backupItemsFor == location)
                loadBackupItems(location);
            m_coreSettingsTimer.start();
        }, 60000);
    } else if (command == "backupDeleteCancel" || command == "backupDeleteRetry") {
        // dialog_delete_backup's Cancel (BackupStatus::Cancel) and Retry while stalled (BreakDelay).
        if (m_deleteBackupStatus)
            m_session->callNoReply(m_deleteBackupStatus, "BackupStatus", command == "backupDeleteCancel" ? "Cancel" : "BreakDelay", {}, {});
    } else if (command == "backupDeleteClose") {
        if (m_deleteBackupStatus)
            m_session->release(std::exchange(m_deleteBackupStatus, uint64_t(0)));
        m_deleteBackupDone = false;
        m_deleteBackupResult.clear();
        m_coreSettingsTimer.start();
    } else if (command == "backupRestore") {
        // {location, machineId, backupName}: after Roon's "Confirm restore". The Core then restores and relaunches;
        // backups.restore carries the progress and result texts. Only with backups.restoreSupported (RestoreBackup2).
        const RoonObject *loc = g.object(juint64(args, "location"));
        const RoonObject *bk = g.object(backups);
        if (isType(loc, ".FileSystemEntry") && bk && bk->field("IsRestoreBackup2Supported").toBool())
            send(backups, calls::backupsRestore2(loc->oid, jstr(args, "machineId"), jstr(args, "backupName")), {});
    } else if (command == "backupRestoreClear") {
        send(backups, calls::backupsClearRestoreProgress(), {});
    } else if (command == "extensionSettingsOpen") {
        // {oid}: an extension that supportsSettings; its layout arrives in extensions[].settings.
        const RoonObject *ext = g.object(juint64(args, "oid"));
        if (!isType(ext, ".RoonApiExtension") || !ext->field("SupportsSettings").toBool())
            return true;
        closeExtensionSettings();
        const uint64_t oid = ext->oid;
        m_extSettingsFor = oid;
        m_extSettings = Json::object({{"loading", true}});
        publishExtensions();
        const Call c = calls::extensionGetSettings();
        m_session->call(oid, c.service, c.method, c.types, c.args, [this, alive, oid](const CallResult &r) {
            if (!alive || m_extSettingsFor != oid)
                return;
            const Value v = r.success ? m_session->graph().decodeReturnValue(r.payload) : Value();
            if (!v.isRef()) {
                m_extSettings = Json::object({{"loading", false}, {"error", r.status}});
                publishExtensions();
                return;
            }
            m_extSettingsObject = v.refOid();
            m_session->retain(m_extSettingsObject);
            publishExtensionSettings();
        }, 30000);
    } else if (command == "extensionSettingsSave" || command == "extensionSettingsButton") {
        // Save: {values, dryRun?, feedback?} -> SaveSettings({"values": ..., "feedback": ...}, dryRun); a dry run reports
        // the field errors first, as Roon's Save does. Button: {buttonId, values} -> ButtonPress(id, values).
        if (!m_extSettingsObject)
            return true;
        const uint64_t obj = m_extSettingsObject;
        const bool save = command == "extensionSettingsSave";
        Json body = Json::object({{"values", jget(args, "values").is_object() ? jget(args, "values") : Json::object()}});
        if (save && jget(args, "feedback").is_object())
            body["feedback"] = jget(args, "feedback");
        const bool dry = save && jbool(args, "dryRun");
        const Call c = save ? calls::extensionSaveSettings(loom::base::dumpJson(body), dry)
                            : calls::extensionButtonPress(jstr(args, "buttonId"), loom::base::dumpJson(jget(body, "values")));
        if (save && !dry)
            m_extSettings["saving"] = true;
        publishExtensions();
        m_session->call(obj, c.service, c.method, c.types, c.args, [this, alive, obj, save, dry](const CallResult &r) {
            if (!alive || m_extSettingsObject != obj)
                return;
            const ValueMap m = r.success ? m_session->graph().decodeReturnValue(r.payload).toMap() : ValueMap();
            const auto get = [&](const char *k) { const auto it = m.find(k); return it == m.end() ? Value() : it->second; };
            Json errors = Json::array();
            for (const Value &e : m_session->graph().decodeInlineList(get("Errors").toByteArray()))
                errors.push_back(e.toString());
            m_extSettings["saving"] = false;
            m_extSettings["result"] = Json::object({{"status", r.status}, {"ok", r.success && get("IsSuccess").toBool()},
                                                    {"dryRun", dry}, {"errors", errors}, {"message", get("Message").toString()}});
            const std::string json = get("SettingsJson").toString();
            if (!json.empty())
                m_extSettings["settings"] = loom::base::parseJson(json);
            if (save && !dry && r.success && get("IsSuccess").toBool())
                closeExtensionSettings();   // saved: Roon closes the dialog and the settings object is done
            publishExtensions();
        }, 30000);
    } else if (command == "extensionSettingsClose") {
        closeExtensionSettings();
        publishExtensions();
    }
    return true;
}

// The open extension's settings as dialog_extension_settings draws them: its name and version, the layout (groups,
// zone pickers, dropdowns, integer and string fields, each with its error) and the values, from SettingsJson.
void LiveSource2::publishExtensionSettings()
{
    if (!m_session || !m_extSettingsObject)
        return;
    const RoonObject *s = m_session->graph().object(m_extSettingsObject);
    const RoonObject *ext = m_session->graph().object(m_extSettingsFor);
    Json out = m_extSettings.is_object() ? m_extSettings : Json::object();
    out["loading"] = s == nullptr || !s->loaded;
    out["title"] = ext ? ext->str("DisplayName") : std::string();
    out["version"] = ext ? ext->str("DisplayVersion") : std::string();
    if (s)
        out["settings"] = loom::base::parseJson(s->str("SettingsJson"));
    m_extSettings = out;
    publishExtensions();
}

void LiveSource2::closeExtensionSettings()
{
    if (m_extSettingsObject && m_session) {
        const Call d = calls::extensionSettingsDestroy();
        m_session->callNoReply(m_extSettingsObject, d.service, d.method, d.types, d.args);
        m_session->release(m_extSettingsObject);
    }
    m_extSettingsObject = 0;
    m_extSettingsFor = 0;
    m_extSettings = Json::object();
}

} // namespace loom::daemon2
