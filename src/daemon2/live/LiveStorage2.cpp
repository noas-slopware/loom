// LiveSource2: Settings > Storage (watched folders) and the Core's folder browser, the way the
// official settings_storage page and dialog_filebrowser do it (Broker.Locations / Broker.FileBrowser).
// Paths are on the Core machine: folders are picked with Drive::GetEntries, never typed.
// Port of src/daemon/LiveStorage.cpp. See docs/ipc-protocol.md "Storage".
#include "LiveSource2.h"
#include "FeatureTexts2.h"
#include "LiveRows2.h"
#include "RowExtras2.h"

#include "daemon2/Ipc.h"

#include "roon2/intern/Args.h"
#include "roon2/intern/GapCalls.h"
#include "roon2/intern/Session.h"
#include "roon2/intern/Wire.h"

#include "base/Bytes.h"
#include "base/Json.h"
#include "base/Strings.h"
#include "base/System.h"
#include "base/Unicode.h"

#include <algorithm>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace loom::daemon2 {

using namespace loom::intern2;
using namespace loom::daemon2::live;
using loom::base::Bytes;
using loom::base::Json;
using loom::base::jbool;
using loom::base::jget;
using loom::base::jhas;
using loom::base::jint;
using loom::base::jstr;
using loom::base::jstringList;

namespace {
std::string typeName(int t)
{
    switch (t) {
    case 104: return "WatchedFolder";
    case 105: return "DefaultMusicFolder";
    case 106: return "CIFSShare";
    default: return std::to_string(t);
    }
}

Bytes stringList(const std::vector<std::string> &l)
{
    BinaryWriter inner;
    inner.flexInt(int64_t(l.size()));
    for (const std::string &s : l)
        inner.string(s);
    BinaryWriter out;
    out.integer(int64_t(inner.size())).raw(inner.data());
    return out.data();
}

// Roon's messages for the storage/share call statuses (settings_storage, dialog_add_share).
std::string storageError(const std::string &status)
{
    static const std::map<std::string, std::string> t{
        {"AlreadyExists", "This folder has already been added."},
        {"InvalidPath", "Invalid path specified."},
        {"NetworkError", "Network error: please check your connection."},
        {"NetworkTimeout", "Network time out: please check your connection."},
        {"Unauthorized", "The username or password is wrong."},
        {"AccessDenied", "This account does not have access to it."},
        {"GuestBlocked", "This share doesn't allow guest access."},
        {"NotFound", "Invalid network path specified."},
        {"NotAvailable", "Host not found."},
    };
    const auto it = t.find(status);
    return it != t.end() ? it->second : loom::base::replaceAll("Unexpected error (%1).", "%1", status);
}

// QString::toULongLong() of a string argument.
uint64_t oidArg(const Json &args, const char *key)
{
    return loom::base::parseUInt64(jstr(args, key)).value_or(0);
}

std::vector<std::string> patternsIn(const ObjectGraph &g, const Bytes &blob)
{
    std::vector<std::string> out;
    for (const Value &p : g.decodeInlineList(blob, PropType::String))
        out.push_back(p.toString());
    return out;
}

Json stringArray(const std::vector<std::string> &l)
{
    Json a = Json::array();
    for (const std::string &s : l)
        a.push_back(s);
    return a;
}
} // namespace

void LiveSource2::publishStorage()
{
    if (!m_session || m_session->state() != Session::State::Ready) {
        m_roon.setStorage(Json::object());
        return;
    }
    const ObjectGraph &g = m_session->graph();
    const RoonObject *broker = g.object(m_session->serviceOid("Broker"));
    const RoonObject *locs = broker ? g.object(broker->ref("Locations")) : nullptr;
    Json rows = Json::array();
    for (const RoonObject *l : g.resolveItems(locs ? g.object(locs->ref("Locations")) : nullptr)) {
        const int category = l->field("Category").toInt();
        if (category != 100)   // WatchedFolder category: folders and shares (not services, Internet Media, ...)
            continue;
        const RoonObject *cfg = g.object(l->ref("Config"));
        const RoonObject *entry = cfg ? g.object(cfg->ref("Location")) : nullptr;
        const std::vector<std::string> ignore = patternsIn(g, cfg ? cfg->field("IgnorePatterns").toByteArray() : Bytes());
        const uint64_t last = l->field("LastScanTime").toULongLong();
        Json row = Json::object();
        row["oid"] = std::to_string(l->oid);
        row["id"] = loom::base::toHex(l->field("LocationId").toByteArray());
        row["name"] = l->str("DisplayName").empty() ? l->str("Name") : l->str("DisplayName");
        row["type"] = typeName(l->field("Type").toInt());
        row["path"] = entry ? entry->str("DisplayPath") : std::string();
        row["isOnline"] = l->field("IsOnline").toBool();
        row["isEnabled"] = l->field("IsEnabled").toBool();
        row["offlineReason"] = l->str("OfflineReason");
        row["isScanning"] = l->field("IsScanning").toBool();
        row["scannedFileCount"] = l->field("ScannedFileCount").toInt();
        row["musicFileCount"] = l->field("MusicFileCount").toInt();
        row["lastScanMs"] = last ? loom::base::dotnetBinaryToMsSinceEpoch(last) : int64_t(0);
        row["realTime"] = l->field("SupportsRealTimeWatching").toBool();
        row["canRemove"] = l->field("SupportsRemove").toBool();
        row["canEnableDisable"] = l->field("SupportsEnableDisable").toBool();
        row["canRescan"] = l->field("SupportsForceScan").toBool();
        row["canEditLocation"] = l->field("SupportsLocationEdit").toBool();
        row["canEditOptions"] = l->field("SupportsOptionsEdit").toBool();
        Json config = Json::object();
        config["ignorePatterns"] = stringArray(ignore);
        config["ignoreItunes"] = cfg && cfg->field("IgnoreItunes").toBool();
        config["ignorePlaylists"] = cfg && cfg->field("IgnorePlaylists").toBool();
        config["rescanDelay"] = cfg ? cfg->field("RescanDelay").toInt() : 0;
        config["schedule"] = cfg && cfg->field("RespectBgWorkSchedule").toBool();
        row["config"] = config;
        rows.push_back(row);
    }
    std::vector<std::string> defaults;
    if (locs)
        defaults = patternsIn(g, locs->field("DefaultIgnorePatterns").toByteArray());
    Json out = Json::object();
    out["locations"] = rows;
    out["defaultIgnorePatterns"] = stringArray(defaults);
    // "Storage problems" (Roon OS tells the Core about its drives) and where to look at them.
    Json issues = Json::array();
    for (const Value &i : locs ? g.decodeInlineList(locs->field("StorageIssues").toByteArray()) : ValueList{})
        if (const Json row = features::storageProblemRow(features::storageProblem(i)); !jstr(row, "key").empty())
            issues.push_back(row);
    out["issues"] = issues;
    if (!issues.empty())
        out["issuesUrl"] = "http://" + m_core.host + "/#storage";
    decorateStorage(out);   // legacy iTunes libraries, import locations (LiveSettingsMore2.cpp)
    m_roon.setStorage(out);
}

bool LiveSource2::handleStorageCommand(const std::string &command, const Json &args)
{
    if (!command.starts_with("storage"))
        return false;
    if (!m_session || m_session->state() != Session::State::Ready)
        return true;
    const ObjectGraph &g = m_session->graph();
    const RoonObject *broker = g.object(m_session->serviceOid("Broker"));
    const uint64_t locs = broker ? broker->ref("Locations") : 0;
    const uint64_t browser = broker ? broker->ref("FileBrowser") : 0;
    if (command == "storageIssueSnooze") {
        // "Remind me tomorrow": the Core marks them, and sends its Locations again.
        std::vector<std::string> keys = loom::base::jstringList(jget(args, "keys"));
        if (const std::string one = jstr(args, "key"); !one.empty())
            keys.push_back(one);
        for (const std::string &key : locs ? keys : std::vector<std::string>{}) {
            const Call c = calls::locationsSnoozeStorageIssue(key);
            m_session->callNoReply(locs, c.service, c.method, c.types, c.args);
        }
        return true;
    }
    const auto life = m_life.guard();
    const std::string cb = "ResultCallback";
    auto done = [this, life](const std::string &ok) {
        return [this, life, ok](const CallResult &r) {
            if (!life)
                return;
            if (!r.success)
                m_roon.notify(storageError(r.status));
            else if (!ok.empty())
                m_roon.notify(ok);
            m_storageTimer.start();
        };
    };
    auto locationArg = [&]() -> uint64_t {
        const uint64_t oid = oidArg(args, "oid");
        const RoonObject *o = g.object(oid);
        return o && o->typeName.ends_with(".Location") ? oid : 0;
    };
    if (command == "storageRefresh") {
        publishStorage();
    } else if (command == "storageRescan" || command == "storageEnable"
               || command == "storageDisable" || command == "storageRemove") {
        const uint64_t loc = locationArg();
        if (!loc || !locs)
            return true;
        const std::string method = command == "storageRescan" ? "ForceScan"
                                 : command == "storageEnable" ? "EnableStorage"
                                 : command == "storageDisable" ? "DisableStorage" : "RemoveStorage";
        m_session->call(locs, "Locations", method, {"Location", cb}, Args().ref(loc).data(),
                        done(command == "storageRemove" ? std::string("Removed the folder from your library.") : std::string()), 30000);
    } else if (command == "storageAdd" || command == "storageEdit") {
        Remoting &rem = m_session->remoting();
        Fields f;
        const bool add = command == "storageAdd";
        const uint64_t entry = oidArg(args, "entry");
        if (add) {
            if (!entry || !g.object(entry))
                return true;
            f.push_back({"Location", Value(entry)});
        } else {
            const RoonObject *l = g.object(locationArg());
            if (!l)
                return true;
            f.push_back({"LocationId", l->field("LocationId")});
            if (entry && g.object(entry))
                f.push_back({"Location", Value(entry)});
        }
        if (jhas(args, "ignorePatterns"))
            f.push_back({"IgnorePatterns", Value(stringList(jstringList(jget(args, "ignorePatterns"))))});
        for (const auto &[key, member] : {std::pair{"ignoreItunes", "IgnoreItunes"}, std::pair{"ignorePlaylists", "IgnorePlaylists"},
                                          std::pair{"schedule", "RespectBgWorkSchedule"}})
            if (jhas(args, key))
                f.push_back({member, Value(jbool(args, key))});
        if (jhas(args, "rescanDelay"))
            f.push_back({"RescanDelay", Value(jint(args, "rescanDelay"))});
        const Bytes spec = buildStruct(rem, add ? "Sooloos.Broker.Api.StorageCreate" : "Sooloos.Broker.Api.StorageEdit", f);
        // dialog_edit_location keeps itself open on a failure and shows Roon's banner: prop callResult (ST-56).
        auto result = [this, life, command, ok = std::string(add ? "Added the folder. Roon will scan it now." : "Saved.")](const CallResult &r) {
            if (!life)
                return;
            Json prop;
            publishCallResult(prop, command, r.success, r.success ? std::string() : r.status,
                              r.success ? std::string() : storageLocationErrorText(r.status));
            m_roon.props().set("callResult", prop);
            m_roon.notify(r.success ? ok : storageLocationErrorText(r.status));
            m_storageTimer.start();
        };
        if (add)
            m_session->call(locs, "Locations", "AddOrUpdateStorage", {"StorageCreate", "ResultCallback<Location>"},
                            Args().raw(spec).data(), result, 30000);
        else
            m_session->call(locs, "Locations", "EditStorage", {"StorageEdit", cb},
                            Args().raw(spec).data(), result, 30000);
    } else if (command == "storageDrives") {
        if (!browser)
            return true;
        // Roon's backup choosers list the Core's Dropbox as well, the music folder chooser doesn't.
        m_storageDropbox = jbool(args, "dropbox");
        const Bytes opts = buildStruct(m_session->remoting(), "Sooloos.Broker.Api.GetDrivesOptions",
                                       Fields{{"EnableShares", Value(true)}, {"EnableAttached", Value(true)},
                                              {"EnableDropbox", Value(m_storageDropbox)}});
        m_session->call(browser, "FileBrowser", "GetDrives", {"GetDrivesOptions", "ResultCallback<Drives>"},
                        Args().raw(opts).data(), [this, life](const CallResult &r) {
            if (!life)
                return;
            if (!r.success) {
                m_roon.notify(storageError(r.status));
                return;
            }
            const ObjectGraph &g = m_session->graph();
            const Value v = g.decodeReturnValue(r.payload);
            const uint64_t drivesOid = v.isRef() ? v.refOid() : 0;
            if (drivesOid)
                m_session->retain(drivesOid);
            for (uint64_t o : std::exchange(m_storageHeld, std::vector<uint64_t>{drivesOid}))
                if (o)
                    m_session->release(o);
            const RoonObject *drives = g.object(drivesOid);
            Json list = Json::array();
            for (const RoonObject *d : g.resolveItems(drives ? g.object(drives->ref("DriveList")) : nullptr)) {
                Json drive = Json::object();
                drive["oid"] = std::to_string(d->oid);
                drive["title"] = d->str("Title");
                drive["subtitle"] = d->str("Subtitle");
                drive["type"] = d->field("Type").toInt();
                drive["error"] = d->str("Error");
                drive["root"] = std::to_string(d->ref("Root"));
                drive["default"] = std::to_string(d->ref("Default"));
                list.push_back(drive);
            }
            Json browse = Json::object();
            browse["drives"] = list;
            m_roon.setStorageBrowse(browse);
        }, 20000);
    } else if (command == "storageEntries" && jint(args, "up") > 0) {
        // The breadcrumb (filebrowser.broo, "click an ancestor to go up"): Roon's Drive.CdUp(count) calls
        // FileSystemEntry.GetParent `count` times from the current folder, then lists the one it reached (Drive.cs:96-140).
        // A failed step shows "Error loading folder" like a failed listing.
        const uint64_t drive = oidArg(args, "drive");
        const uint64_t entry = oidArg(args, "entry");
        if (!g.object(drive) || !g.object(entry))
            return true;
        auto step = std::make_shared<std::function<void(uint64_t, int)>>();
        *step = [this, life, drive, step](uint64_t from, int left) {
            m_session->call(from, "FileSystemEntry", "GetParent", {"ResultCallback<FileSystemEntry>"}, {},
                            [this, life, drive, step, left](const CallResult &r) {
                if (!life)
                    return;
                const Value v = r.success ? m_session->graph().decodeReturnValue(r.payload) : Value();
                const uint64_t parent = v.isRef() ? v.refOid() : 0;
                if (!parent) {
                    Json b = asObject(m_roon.storageBrowse());
                    b["error"] = "Error loading folder";
                    m_roon.setStorageBrowse(b);
                    return;
                }
                m_session->retain(parent);
                m_storageHeld.push_back(parent);
                if (left > 1) {
                    (*step)(parent, left - 1);
                    return;
                }
                handleStorageCommand("storageEntries", Json{{"drive", std::to_string(drive)}, {"entry", std::to_string(parent)}});
            }, 20000);
        };
        (*step)(entry, jint(args, "up"));
    } else if (command == "storageEntries" || command == "storageNewFolder") {
        const uint64_t drive = oidArg(args, "drive");
        const uint64_t entry = oidArg(args, "entry");
        if (!g.object(drive) || !g.object(entry))
            return true;
        auto list = [this, life, drive, entry]() {
            const Bytes opts = buildStruct(m_session->remoting(), "Sooloos.Broker.Api.GetEntriesOptions", Fields{});
            m_session->call(drive, "Drive", "GetEntries",
                            {"GetEntriesOptions", "FileSystemEntry", "ResultCallback<IList<FileSystemEntry>>"},
                            Args().raw(opts).ref(entry).data(), [this, life, drive, entry](const CallResult &r) {
                if (!life)
                    return;
                Json b = asObject(m_roon.storageBrowse());
                if (!r.success) {
                    b["error"] = "Error loading folder";
                    m_roon.setStorageBrowse(b);
                    return;
                }
                const ObjectGraph &g = m_session->graph();
                // Roon's Drive.Cd lists every entry that isn't hidden, folders first, then by name; the rows draw the size
                // (format_file_size) on files only (filebrowser.broo:476-478). Folders stay in `entries`, files go to `files`.
                std::vector<Json> entries, fileRows;
                for (const Value &v : g.decodeListReturn(r.payload)) {
                    const RoonObject *e = v.isRef() ? g.object(v.refOid()) : nullptr;
                    if (!e || e->field("IsHidden").toBool())
                        continue;
                    const bool dir = e->field("IsDirectory").toBool();
                    if (dir) {
                        m_session->retain(e->oid);
                        m_storageHeld.push_back(e->oid);
                    }
                    Json row = Json::object();
                    row["oid"] = std::to_string(e->oid);
                    row["name"] = e->str("Name");
                    row["path"] = e->str("DisplayPath");
                    row["restricted"] = e->field("IsRestrictedAccess").toBool();
                    row["readOnly"] = e->field("IsReadOnly").toBool();
                    row["isDirectory"] = dir;
                    const int64_t size = e->field("Size").toLongLong();
                    row["size"] = size;
                    row["sizeText"] = dir ? std::string() : formatFileSize(size);
                    (dir ? entries : fileRows).push_back(std::move(row));
                }
                auto byName = [](const Json &a, const Json &b) {
                    return loom::base::compareCaseInsensitive(jstr(a, "name"), jstr(b, "name")) < 0;
                };
                std::sort(entries.begin(), entries.end(), byName);
                std::sort(fileRows.begin(), fileRows.end(), byName);
                Json sorted = Json::array();
                for (Json &e : entries)
                    sorted.push_back(std::move(e));
                Json files = Json::array();
                for (Json &e : fileRows)
                    files.push_back(std::move(e));
                b["files"] = files;
                const RoonObject *cur = g.object(entry);
                b["drive"] = std::to_string(drive);
                b["entry"] = std::to_string(entry);
                b["path"] = cur ? cur->str("DisplayPath") : std::string();
                b["isRoot"] = cur && cur->field("IsRoot").toBool();
                // $showrestrictedwarning = the current folder's IsRestrictedAccess (Drive.AtRestrictedAccess,
                // filebrowser.broo:183): "Using this directory is not recommended in Roon. ..."
                b["restricted"] = cur && cur->field("IsRestrictedAccess").toBool();
                b["readOnly"] = cur && cur->field("IsReadOnly").toBool();
                b["parent"] = std::string();
                b["entries"] = sorted;
                b.erase("error");
                m_roon.setStorageBrowse(b);
            }, 20000);
        };
        if (command == "storageNewFolder") {
            const std::string name = loom::base::trimmed(jstr(args, "name"));
            if (name.empty())
                return true;
            m_session->call(drive, "Drive", "NewFolder",
                            {"string", "FileSystemEntry", "ResultCallback<FileSystemEntry>"},
                            Args().str(name).ref(entry).data(), [this, life, list](const CallResult &r) {
                if (!life)
                    return;
                if (!r.success)
                    m_roon.notify(storageError(r.status));
                list();
            }, 20000);
        } else {
            list();
        }
    } else if (command == "storageAddShare") {
        if (!browser)
            return true;
        const Bytes cfg = buildStruct(m_session->remoting(), "Sooloos.Broker.Api.CIFSConfig", Fields{
            {"NetworkPath", Value(jstr(args, "path"))},
            {"Username", Value(jstr(args, "username"))},
            {"Password", Value(jstr(args, "password"))},
            {"Workgroup", Value(jstr(args, "workgroup"))}});
        m_session->call(browser, "FileBrowser", "AddShareDrive", {"CIFSConfig", "ResultCallback<Drive>"},
                        Args().raw(cfg).data(), [this, life](const CallResult &r) {
            if (!life)
                return;
            // dialog_add_share's banner (ST-62): prop callResult.
            Json prop;
            publishCallResult(prop, "storageAddShare", r.success, r.success ? std::string() : r.status,
                              r.success ? std::string() : addShareErrorText(r.status));
            m_roon.props().set("callResult", prop);
            if (!r.success)
                m_roon.notify(addShareErrorText(r.status));
            handleStorageCommand("storageDrives", Json{{"dropbox", m_storageDropbox}});
        }, 30000);
    } else if (command == "storageRemoveShare") {
        const uint64_t drive = oidArg(args, "drive");
        if (browser && g.object(drive)) {
            m_session->callNoReply(browser, "FileBrowser", "RemoveShareDrive", {"Drive"}, Args().ref(drive).data());
            handleStorageCommand("storageDrives", Json{{"dropbox", m_storageDropbox}});
        }
    } else if (command == "storageCloseBrowse") {
        for (uint64_t o : std::exchange(m_storageHeld, std::vector<uint64_t>{}))
            if (o)
                m_session->release(o);
        m_roon.setStorageBrowse(Json::object());
    }
    return true;
}

} // namespace loom::daemon2
