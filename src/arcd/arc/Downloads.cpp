#include "Downloads.h"

#include "loom/Rows.h"

#include "Cloud.h"

#include "base/Log.h"
#include "base/Strings.h"
#include "base/System.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cerrno>
#include <cstring>
#include <filesystem>
#include <sys/statvfs.h>
#include <unistd.h>

namespace arc {

using namespace loom::base;

namespace {

constexpr int64_t kGiB = 1073741824;
constexpr int64_t kSmartMin = 5 * kGiB;           // the STORAGE slider's minimum and the activation margin (17.4)
constexpr int64_t kSmartIntervalMs = 15 * 60 * 1000;
constexpr int kMaxRetries = 3;
const char *kQualities[] = {"original", "cd", "lossyHigh", "lossy"};

bool validQuality(const std::string &q)
{
    return std::find_if(std::begin(kQualities), std::end(kQualities), [&](const char *x) { return q == x; }) != std::end(kQualities);
}

std::string itemKey(const std::string &type, const std::string &id) { return type + ":" + id; }

std::string safeName(std::string s)
{
    for (auto &c : s)
        if (c == ':' || c == '/' || std::strchr("*?\"<>|\\", c))
            c = '_';
    return s;
}

uint32_t be32(const char *p)
{
    return (uint32_t(uint8_t(p[0])) << 24) | (uint32_t(uint8_t(p[1])) << 16) | (uint32_t(uint8_t(p[2])) << 8) | uint32_t(uint8_t(p[3]));
}

} // namespace

// ---- ETDP ---------------------------------------------------------------------------------------------------------

bool EtdpParser::feed(std::string_view bytes, const std::function<bool(Kind, std::string_view)> &onPacket)
{
    if (m_end && !bytes.empty())
        return false;   // nothing may follow "end "
    m_buf.append(bytes);
    size_t pos = 0;
    while (m_buf.size() - pos >= 8) {
        const char *h = m_buf.data() + pos;
        const uint32_t len = be32(h + 4);
        Kind kind;
        if (std::memcmp(h, "meta", 4) == 0)
            kind = Kind::Meta;
        else if (std::memcmp(h, "data", 4) == 0)
            kind = Kind::Data;
        else if (std::memcmp(h, "end ", 4) == 0)
            kind = Kind::End;
        else
            return false;
        if (len > 64u * 1024 * 1024)
            return false;
        if (m_buf.size() - pos - 8 < len)
            break;
        if ((kind == Kind::Meta && m_meta) || (kind != Kind::Meta && !m_meta))
            return false;
        if (kind == Kind::Meta)
            m_meta = true;
        if (kind == Kind::End) {
            m_end = true;
            if (m_buf.size() - pos - 8 - len > 0)
                return false;
        }
        if (!onPacket(kind, std::string_view(m_buf).substr(pos + 8, len)))
            return false;
        pos += 8 + len;
    }
    m_buf.erase(0, pos);
    return true;
}

// ---- the manager --------------------------------------------------------------------------------------------------

struct Downloads::Active {
    std::string key, trackId, quality;
    bool details = false;   // every track is here, the page or the TrackLites are not
    uint64_t httpId = 0;
    std::FILE *file = nullptr;
    std::string partPath, finalPath;
    EtdpParser parser;
    int64_t received = 0;
    int64_t expected = 0;
    Json meta, playbackInfo;
    bool failed = false;
    std::string error;
    ~Active()
    {
        if (file)
            std::fclose(file);
    }
};

Downloads::Downloads(Config &config, Store &store, Session &session, Library &library, SyncManager &sync, Images &images,
                     Environment &env, ipc::PropStore &props, ipc::ModelStore &models)
    : m_config(config), m_store(store), m_session(session), m_library(library), m_sync(sync), m_images(images), m_env(env),
      m_props(props), m_models(models)
{
    m_models.rows("downloads", {"id", "objectType", "objectId", "mode", "status", "quality", "requestedAt", "completedAt",
                                "sizeBytes", "tracksTotal", "tracksDone", "progress", "title", "subtitle", "imageUri", "image", "format", "error"});
    m_library.outdated.connect(m_life, [this] { offerObjects(); });
    m_smartTimer.setSingleShot(true);
    m_smartTimer.setCallback([this] { smartRequest(false); });
    m_retryTimer.setSingleShot(true);
    m_retryTimer.setCallback([this] { pump(); });
    m_session.readyChanged.connect(m_life, [this] {
        if (!m_session.ready())
            return;
        if (root() != m_root)
            load();
        schedulePump();
    });
    m_session.offlineChanged.connect(m_life, [this] {
        if (m_session.offline())
            cancelActive();
        schedulePump();
        publish();
    });
    m_session.loggedOut.connect(m_life, [this] {
        // The downloads stay on disk for this Core and user (ARC restores them at the next sign-in).
        cancelActive();
        m_smartTimer.stop();
        m_root.clear();
        m_fetching.clear();
        m_index = Json::object();
        publish();
    });
    m_session.profileChanged.connect(m_life, [this] {
        if (jbool(jget(m_store.data(), "smartDownloads"), "enabled"))
            smartRequest(true);
    });
    m_env.changed.connect(m_life, [this] {
        const Json &ds = jget(m_store.data(), "downloadSettings");
        if (m_active && jboolOr(ds, "wifiOnly", true) && m_env.cellular()) {
            // Off Wi-Fi: the transfer stops (a "Download anyway" item may go on).
            const Json &item = jget(jget(m_index, "items"), m_active->key);
            if (!jbool(item, "force"))
                cancelActive();
        }
        schedulePump();
        publish();
        if (smartBlocked().empty() && !m_smartTimer.isActive())
            armSmartTimer();
    });
    m_sync.synced.connect(m_life, [this](bool reset) {
        // The Core lost this client's download state with the token: tell it again what is here (18.3).
        if (reset)
            for (const auto &[k, item] : jget(m_index, "items").items())
                if (jstr(item, "status") == "completed")
                    m_sync.addMutation({{"mutationType", "downloadCompleted"}, {"profileId", m_session.profileId()},
                                        {"item", {{"objectType", jstr(item, "objectType")}, {"objectId", jstr(item, "objectId")}}},
                                        {"downloadMode", jstr(item, "mode")}, {"downloadQuality", jstr(item, "quality")},
                                        {"downloadSizeBytes", jint64(item, "sizeBytes")}});
        // "Performing conditional Smart Downloads update request after sync" (no smart mutation pending).
        if (!m_sync.hasPending("downloadCompleted") && !m_sync.hasPending("downloadRemoved"))
            smartRequest(false);
    });
}

Downloads::~Downloads()
{
    m_life.reset();
    if (m_active && m_active->httpId)
        http::Client::instance().cancel(m_active->httpId);
}

std::string Downloads::root() const
{
    const std::string core = jstr(m_store.data(), "coreId"), user = jstr(m_store.data(), "userId");
    if (core.empty() || user.empty())
        return {};
    return m_config.dataDir + "/downloads/" + safeName(core + "-" + user);
}

void Downloads::start()
{
    mkpath(m_config.dataDir, 0700);
    load();
    publish();
    schedulePump();
    armSmartTimer();
}

void Downloads::load()
{
    m_root = root();
    m_fetching.clear();
    m_index = Json::object();
    if (!m_root.empty()) {
        mkpath(m_root + "/media", 0700);
        mkpath(m_root + "/pages", 0700);
        mkpath(m_root + "/images", 0700);
        m_images.addFallbackDir(m_root + "/images");
        if (auto b = readFile(m_root + "/index.json")) {
            bool ok = false;
            Json j = parseJson(*b, &ok);
            if (ok && j.is_object())
                m_index = j;
        }
    }
    for (const char *k : {"items", "tracks"})
        if (!m_index[k].is_object())
            m_index[k] = Json::object();
    // Transfers cut by a restart start again from byte 0 (16.2: ARC restarts every interrupted track).
    for (auto &[id, t] : m_index["tracks"].items())
        if (jstr(t, "status") == "inProgress")
            t["status"] = "pending";
    offerObjects();
    std::error_code ec;
    if (!m_root.empty())
        for (const auto &e : std::filesystem::directory_iterator(m_root + "/media", ec))
            if (e.path().extension() == ".part")
                ::unlink(e.path().c_str());
}

// What was stored with the downloads is known offline (objects for the browsers and pages, tracks for queues).
void Downloads::offerObjects()
{
    for (const auto &[k, item] : m_index["items"].items())
        if (const Json &o = jget(item, "object"); o.is_object())
            m_library.rememberObject(jstr(item, "objectId"), o);
    for (const auto &[id, t] : m_index["tracks"].items())
        if (const Json &lite = jget(t, "track"); lite.is_object())
            m_library.rememberObject(id, lite);
}

void Downloads::saveIndex()
{
    if (m_root.empty())
        return;
    std::string err;
    if (!writeFileAtomic(m_root + "/index.json", dumpJson(m_index), mode_t(0600), &err))
        logWarning("arcd: downloads index: {}", err);
}

Json Downloads::storage() const
{
    struct statvfs sv {};
    const std::string dir = m_root.empty() ? m_config.dataDir : m_root;
    int64_t total = 0, freeb = 0;
    if (::statvfs(dir.c_str(), &sv) == 0) {
        total = int64_t(sv.f_blocks) * int64_t(sv.f_frsize);
        freeb = int64_t(sv.f_bavail) * int64_t(sv.f_frsize);
    }
    const int64_t roon = totalBytes();
    return {{"totalBytes", total}, {"freeBytes", freeb}, {"roonBytes", roon}, {"usedBytes", std::max<int64_t>(0, total - freeb - roon)},
            {"bufferBytes", m_config.storageBufferMiB << 20}};
}

int64_t Downloads::totalBytes() const
{
    int64_t n = 0;
    for (const auto &[id, t] : jget(m_index, "tracks").items())
        n += jint64(t, "fileSize");
    return n;
}

int64_t Downloads::smartBytes() const
{
    int64_t n = 0;
    for (const auto &[k, item] : jget(m_index, "items").items())
        if (jstr(item, "mode") == "smart")
            n += jint64(item, "sizeBytes");
    return n;
}

bool Downloads::manualPending() const
{
    for (const auto &[k, item] : jget(m_index, "items").items())
        if (jstr(item, "mode") == "manual" && jstr(item, "status") != "completed" && jstr(item, "status") != "failed")
            return true;
    return false;
}

Json Downloads::localTrack(const std::string &trackId) const
{
    const Json &t = jget(jget(m_index, "tracks"), trackId);
    if (!t.is_object() || jstr(t, "file").empty() || jint64(t, "fileSize") <= 0)
        return Json();
    // A track waiting for a new quality still plays from the old file.
    const std::string path = m_root + "/media/" + jstr(t, "file");
    if (!fileExists(path))
        return Json();
    return {{"path", path}, {"playbackInfo", jget(t, "playbackInfo")}, {"meta", jget(t, "meta")}, {"track", jget(t, "track")}};
}

Json Downloads::itemTracks(const std::string &type, const std::string &id) const
{
    Json out = Json::array();
    const Json &item = jget(jget(m_index, "items"), itemKey(type, id));
    for (const auto &tid : jget(item, "trackIds")) {
        const Json &t = jget(jget(m_index, "tracks"), jstr(tid));
        if (!localTrack(jstr(tid)).is_null()) {
            Json lite = jget(t, "track").is_object() ? jget(t, "track") : Json {{"trackId", tid}};
            out.push_back(lite);
        }
    }
    return out;
}

std::vector<std::pair<std::string, std::string>> Downloads::completedItems() const
{
    std::vector<std::pair<std::string, const Json *>> v;
    for (const auto &[k, item] : jget(m_index, "items").items())
        if (jstr(item, "status") == "completed")
            v.push_back({jstr(item, "completedAt"), &item});
    std::stable_sort(v.begin(), v.end(), [](const auto &a, const auto &b) { return a.first > b.first; });
    std::vector<std::pair<std::string, std::string>> out;
    for (const auto &[at, ip] : v)
        out.push_back({jstr(*ip, "objectType"), jstr(*ip, "objectId")});
    return out;
}

std::optional<Json> Downloads::cachedPage(const std::string &kind, const Json &args) const
{
    std::string id = kind == "album" ? jstr(args, "albumId") : kind == "playlist" ? jstr(args, "playlistId") : "";
    if (id.empty() || m_root.empty())
        return std::nullopt;
    if (!jget(jget(m_index, "items"), itemKey(kind, id)).is_object())
        return std::nullopt;
    auto b = readFile(m_root + "/pages/" + safeName(kind + "-" + id) + ".json");
    if (!b)
        return std::nullopt;
    bool ok = false;
    Json j = parseJson(*b, &ok);
    if (!ok || !j.is_array())
        return std::nullopt;
    return j;
}

Json Downloads::offlineObjects(const std::string &kind) const
{
    Json out = Json::array();
    for (const auto &[k, item] : jget(m_index, "items").items())
        if (kind == "albums" && jstr(item, "objectType") == "album" && jget(item, "object").is_object() && !itemTracks("album", jstr(item, "objectId")).empty())
            out.push_back(jget(item, "object"));
    return out;
}

// ---- requests -----------------------------------------------------------------------------------------------------

void Downloads::request(const std::string &type, const std::string &id, const std::string &mode, bool force, ipc::Reply reply)
{
    if (type != "album" && type != "playlist")
        return reply(false, "objectType is album or playlist");
    if (!safeRouteId(id))
        return reply(false, "a valid objectId is required");
    if (m_root.empty())
        return reply(false, "no Roon Server yet");
    if (m_session.offline())
        return reply(false, "ARC is offline. Go online or listen to your Downloads");
    const Json &ds = jget(m_store.data(), "downloadSettings");
    const std::string quality = jstrOr(ds, "quality", "lossyHigh");
    const std::string key = itemKey(type, id);
    Json &items = m_index["items"];
    if (items.contains(key)) {
        Json &item = items[key];
        if (mode == "manual" && jstr(item, "mode") == "smart") {
            // "Keep in downloads": a smart download becomes a manual one.
            item["mode"] = "manual";
            if (jstr(item, "status") == "completed")
                m_sync.addMutation({{"mutationType", "downloadCompleted"}, {"profileId", m_session.profileId()},
                                    {"item", {{"objectType", type}, {"objectId", id}}}, {"downloadMode", "manual"},
                                    {"downloadQuality", jstr(item, "quality")}, {"downloadSizeBytes", jint64(item, "sizeBytes")}});
        }
        if (jstr(item, "status") == "failed") {
            item["status"] = "queued";
            item["retries"] = 0;
            item.erase("error");
        }
        if (force)
            item["force"] = true;
        saveIndex();
        publish();
        schedulePump();
        return reply(true, Json {{"queued", true}, {"objectType", type}, {"objectId", id}});
    }
    if (mode == "manual" && !force && jboolOr(ds, "wifiOnly", true) && m_env.cellular()) {
        // "You're not on WiFi" / "Downloading this album will use <size> of mobile data": the frontend asks first.
        m_session.coreCall("/download/" + type + "/" + id + "/info?quality=" + quality, Json(), [reply](CoreReply &r) {
            int64_t bytes = 0;
            for (const auto &t : jget(r.value, "tracks"))
                bytes += int64_t(jdouble(t, "estimatedSizeBytes"));
            reply(true, Json {{"queued", false}, {"needsConfirmation", "cellular"}, {"estimatedBytes", bytes}});
        });
        return;
    }
    Json obj = m_library.cachedObject(id);
    if (type == "playlist" && !obj.is_object())
        if (auto *pl = m_models.rows("playlists"))
            for (const auto &row : pl->rows())
                if (jstr(row, "playlistId") == id)
                    obj = row;
    items[key] = {{"objectType", type}, {"objectId", id}, {"mode", mode}, {"quality", quality}, {"status", "queued"},
                  {"requestedAt", isoNow()}, {"completedAt", nullptr}, {"trackIds", Json::array()}, {"sizeBytes", 0},
                  {"object", obj}, {"force", force}, {"retries", 0}, {"prepared", false}};
    saveIndex();
    publish();
    schedulePump();
    if (type == "album" && !obj.is_object())
        // The row's title and cover before the transfer starts (a paused or waiting queue shows them too).
        m_library.fetchObjects({id}, [this, key, id, g = m_life.guard()](bool ok, const Json &objs) {
            if (!g || !ok || !m_index["items"].contains(key) || !jget(objs, id).is_object())
                return;
            m_index["items"][key]["object"] = jget(objs, id);
            saveIndex();
            publish();
        });
    reply(true, Json {{"queued", true}, {"objectType", type}, {"objectId", id}});
}

void Downloads::schedulePump()
{
    if (m_pumpQueued)
        return;
    m_pumpQueued = true;
    Loop::instance().invokeLater([this] {
        m_pumpQueued = false;
        pump();
    }, m_life.guard());
}

std::string Downloads::blockedReason(const Json &item) const
{
    if (m_root.empty())
        return "noConnectivity";
    if (m_session.offline() || !m_env.online())
        return "noConnectivity";
    if (m_paused)
        return "paused";
    const Json st = storage();
    if (jint64(st, "freeBytes") < jint64(st, "bufferBytes"))
        return "outOfStorage";
    if (jboolOr(jget(m_store.data(), "downloadSettings"), "wifiOnly", true) && m_env.cellular() && !jbool(item, "force"))
        return "noWifiConnectivity";
    return {};
}

void Downloads::pump()
{
    if (m_active)
        return publish();
    // Manual downloads first, then smart ones; each in the order they were asked for.
    std::vector<std::string> keys;
    for (const auto &[k, item] : m_index["items"].items())
        if (jstr(item, "status") != "completed" && jstr(item, "status") != "failed")
            keys.push_back(k);
    std::stable_sort(keys.begin(), keys.end(), [this](const std::string &a, const std::string &b) {
        const Json &x = m_index["items"][a], &y = m_index["items"][b];
        const bool mx = jstr(x, "mode") == "manual", my = jstr(y, "mode") == "manual";
        if (mx != my)
            return mx;
        return jstr(x, "requestedAt") < jstr(y, "requestedAt");
    });
    m_state = keys.empty() ? "operational" : "active";
    if (keys.empty())
        return publish();
    const std::string key = keys.front();
    Json &item = m_index["items"][key];
    if (const std::string why = blockedReason(item); !why.empty()) {
        m_state = why;
        return publish();
    }
    if (!jbool(item, "prepared"))
        return prepare(key);
    for (const auto &tid : item["trackIds"]) {
        const Json &t = jget(m_index["tracks"], jstr(tid));
        const std::string st = jstr(t, "status");
        if (st != "completed" || jstr(t, "quality") != jstr(item, "quality"))
            return downloadTrack(key, jstr(tid));
    }
    // Without its page and TrackLites an item can't be opened offline: it isn't complete before they are stored.
    if (!jbool(item, "pageStored") || !jbool(item, "tracksStored"))
        return waitForDetails(key);
    completeItem(key);
    schedulePump();
}

void Downloads::prepare(const std::string &key)
{
    Json &item = m_index["items"][key];
    const std::string type = jstr(item, "objectType"), id = jstr(item, "objectId"), quality = jstr(item, "quality");
    m_active = std::make_unique<Active>();
    m_active->key = key;
    publish();
    m_session.coreCall("/download/" + type + "/" + id + "/info?quality=" + quality, Json(),
                       [this, key, g = m_life.guard()](CoreReply &r) {
        if (!g || !m_active || m_active->key != key)
            return;
        if (!m_index["items"].contains(key)) {
            m_active.reset();
            return schedulePump();
        }
        if (!r.ok()) {
            const bool permanent = r.status == 404;
            return finishTrack(false, permanent, permanent ? "Not available for download" : (r.error.empty() ? "HTTP " + std::to_string(r.status) : r.error));
        }
        Json &item = m_index["items"][key];
        std::vector<std::string> ids;
        Json &tracks = m_index["tracks"];
        for (const auto &t : jget(r.value, "tracks")) {
            const std::string tid = jstr(t, "trackId");
            if (tid.empty())
                continue;
            ids.push_back(tid);
            Json &tr = tracks[tid];
            if (!tr.is_object())
                tr = {{"trackId", tid}, {"status", "pending"}, {"refs", Json::array()}, {"fileSize", 0}};
            tr["estimatedSize"] = jdouble(t, "estimatedSizeBytes");
            if (std::find(tr["refs"].begin(), tr["refs"].end(), Json(key)) == tr["refs"].end())
                tr["refs"].push_back(key);
        }
        item["trackIds"] = Json(ids);
        item["pageStored"] = item["tracksStored"] = false;
        item["prepared"] = true;
        // The transfer does not wait for these, only the item's completion does.
        fetchDetails(key);
        saveIndex();
        m_active.reset();
        schedulePump();
    });
}

void Downloads::fetchDetails(const std::string &key)
{
    const Json &item = m_index["items"][key];
    if (!jbool(item, "tracksStored") && m_fetching.insert("tracks " + key).second)
        m_library.fetchTracks(jstringList(jget(item, "trackIds")), [this, key, root = m_root, g = m_life.guard()](bool ok, const Json &lites) {
            if (!g || root != m_root)
                return;
            m_fetching.erase("tracks " + key);
            if (!m_index["items"].contains(key))
                return;
            if (!ok)
                return detailDone(key, false, "tracks: " + jstr(lites));
            for (const auto &t : lites)
                if (Json &tr = m_index["tracks"][jstr(t, "trackId")]; tr.is_object())
                    tr["track"] = t;
            Json &item = m_index["items"][key];
            if (!jget(item, "object").is_object() && jstr(item, "objectType") == "album" && !lites.empty())
                item["object"] = jget(jat(lites, 0), "album");
            item["tracksStored"] = true;
            saveIndex();
            publish();
            detailDone(key, true, {});
        });
    if (!jbool(item, "pageStored") && m_fetching.insert("page " + key).second)
        cachePage(key);
}

void Downloads::waitForDetails(const std::string &key)
{
    m_active = std::make_unique<Active>();
    m_active->key = key;
    m_active->details = true;
    m_state = "active";
    publish();
    fetchDetails(key);
}

void Downloads::detailDone(const std::string &key, bool ok, const std::string &error)
{
    // Before the tracks are here nothing waits: what is missing then is fetched again.
    if (!m_active || !m_active->details || m_active->key != key)
        return;
    const Json &item = m_index["items"][key];
    if (!ok || (jbool(item, "pageStored") && jbool(item, "tracksStored")))
        finishTrack(ok, false, error);
}

void Downloads::cachePage(const std::string &key)
{
    const Json &item = m_index["items"][key];
    const std::string type = jstr(item, "objectType"), id = jstr(item, "objectId");
    Json body = {{"profileId", m_session.profileId()}, {"browseSettings", m_library.browseSettings()}};
    body[type == "album" ? "albumId" : "playlistId"] = id;
    auto frags = std::make_shared<Json>(Json::array());
    CoreConnection::PageHandlers h;
    h.onFragment = [frags](PageFragment &f) {
        frags->push_back({{"type", f.type}, {"id", f.id.empty() ? Json() : Json(f.id)}, {"value", f.value}});
    };
    h.onDone = [this, key, type, id, frags, root = m_root, g = m_life.guard()](bool ok, const std::string &err, long) {
        if (!g || root != m_root)
            return;
        m_fetching.erase("page " + key);
        if (!m_index["items"].contains(key))
            return;
        if (!ok)
            return detailDone(key, false, "page: " + err);
        m_session.core().expandAll(*frags);
        if (!writeFileAtomic(m_root + "/pages/" + safeName(type + "-" + id) + ".json", dumpJson(*frags), mode_t(0600)))
            return detailDone(key, false, "cannot write the page");
        m_index["items"][key]["pageStored"] = true;
        // The cover (and the page's own object, when the item has none yet).
        std::string cover;
        for (const auto &f : *frags) {
            if (jstr(f, "type") == "object.album" && jstr(f, "id") == id)
                cover = jstr(jget(f, "value"), "imageUri");
            if (jstr(f, "type") == "page.playlist.info") {
                const Json &pl = jget(jget(f, "value"), "playlist");
                if (!jget(m_index["items"][key], "object").is_object())
                    m_index["items"][key]["object"] = pl;
                const Json &uris = jget(pl, "imageUris");
                cover = uris.is_array() && !uris.empty() ? jstr(uris[0]) : jstr(pl, "coverImageUri");
            }
            if (jstr(f, "type") == "object.album" && jstr(f, "id") == id && !jget(m_index["items"][key], "object").is_object())
                m_index["items"][key]["object"] = jget(f, "value");
        }
        saveIndex();
        publish();
        detailDone(key, true, {});
        if (cover.empty())
            return;
        for (const char *scale : {"300sq", "600sq"})
            m_images.get(cover, scale, [this, g](bool ok2, const std::string &path) {
                if (!g || !ok2 || m_root.empty())
                    return;
                std::error_code ec;
                std::filesystem::copy_file(path, m_root + "/images/" + std::filesystem::path(path).filename().string(),
                                           std::filesystem::copy_options::overwrite_existing, ec);
            });
    };
    m_session.corePage("/pages/" + type, body, h);
}

void Downloads::downloadTrack(const std::string &key, const std::string &trackId)
{
    const Json &item = m_index["items"][key];
    const std::string quality = jstr(item, "quality");
    m_active = std::make_unique<Active>();
    m_active->key = key;
    m_active->trackId = trackId;
    m_active->quality = quality;
    m_active->expected = int64_t(jdouble(m_index["tracks"][trackId], "estimatedSize"));
    m_index["tracks"][trackId]["status"] = "inProgress";
    m_state = "active";
    publish();
    // 1. playback info for the download (kept for offline leveling and the signal path)
    m_session.coreCall("/playback/info/" + trackId + "?quality=" + quality + "&mode=download", Json(),
                       [this, key, trackId, quality, g = m_life.guard()](CoreReply &r) {
        if (!g || !m_active || m_active->trackId != trackId)
            return;
        if (!r.ok())
            return finishTrack(false, r.status == 404, r.status == 404 ? "Not available for download"
                                                                        : "playback/info: " + (r.error.empty() ? "HTTP " + std::to_string(r.status) : r.error));
        m_active->playbackInfo = r.value;
        std::string playbackId = jstr(r.value, "playbackTrackId");
        if (playbackId.empty())
            playbackId = trackId;
        // 2. the media URI, as for streaming; 3. ETDP from the Core
        m_session.cloud().playbackUri(m_session.core().coreId(), playbackId, quality, [this, trackId, quality, g](bool ok, const Json &u) {
            if (!g || !m_active || m_active->trackId != trackId)
                return;
            if (!ok || jstr(u, "status") != "Success")
                return finishTrack(false, false, "playbackuri: " + (ok ? jstr(u, "status") : jstr(u)));
            std::string media;
            for (const auto &x : jget(u, "playbackUris")) {
                const std::string url = m_session.core().expandApiUri(jstr(x));
                if (m_session.core().isCoreUrl(url) && (media.empty() || url.starts_with(m_session.core().endpoint() + "/")))
                    media = url;
            }
            if (media.empty())
                return finishTrack(false, true, "Not available for download");
            media += std::string(media.find('?') == std::string::npos ? "?" : "&") + "mode=download&quality=" + quality;
            http::Request req = m_session.core().coreRequest(media);
            req.timeoutMs = 0;
            req.connectTimeoutMs = 10000;
            http::StreamHandlers h;
            h.onHeaders = [this, trackId](const http::Response &head) {
                if (!m_active || m_active->trackId != trackId)
                    return false;
                if (head.status != 200) {
                    m_active->failed = true;
                    m_active->error = head.status == 406 ? "Not available for download" : "HTTP " + std::to_string(head.status);
                    return false;
                }
                if (head.header("content-type") != "roon/etdp") {
                    m_active->failed = true;
                    m_active->error = "the core does not support ETDP protocol";
                    return false;
                }
                return true;
            };
            h.onData = [this, trackId](std::string_view chunk) {
                if (!m_active || m_active->trackId != trackId)
                    return http::DataResult::Stop;
                Active &a = *m_active;
                const bool ok2 = a.parser.feed(chunk, [this, &a](EtdpParser::Kind k, std::string_view payload) {
                    if (k == EtdpParser::Kind::Meta) {
                        bool okj = false;
                        a.meta = parseJson(payload, &okj);
                        if (!okj || !a.meta.is_object())
                            return false;
                        std::string ext = jstr(a.meta, "file_extension");
                        if (ext.empty() || ext.size() > 8 || ext[0] != '.' || ext.find('/') != std::string::npos)
                            ext = ".bin";
                        a.finalPath = m_root + "/media/" + safeName(a.trackId) + ext;
                        a.partPath = a.finalPath + ".part";
                        a.file = std::fopen(a.partPath.c_str(), "wbe");
                        return a.file != nullptr;
                    }
                    if (k == EtdpParser::Kind::Data) {
                        if (!payload.empty() && std::fwrite(payload.data(), 1, payload.size(), a.file) != payload.size())
                            return false;
                        a.received += int64_t(payload.size());
                        return true;
                    }
                    return true;   // end
                });
                if (!ok2) {
                    a.failed = true;
                    if (a.error.empty())
                        a.error = "ETDP stream broken";
                    return http::DataResult::Stop;
                }
                // Progress at most twice a second (the rows and the storage line are rebuilt each time).
                if (const int64_t now = Loop::nowMs(); now - m_progressAt >= 500) {
                    m_progressAt = now;
                    publish();
                }
                return http::DataResult::Continue;
            };
            h.onDone = [this, trackId](http::Response &resp) {
                if (!m_active || m_active->trackId != trackId)
                    return;
                Active &a = *m_active;
                if (a.parser.ended() && !a.failed) {
                    if (a.file && std::fclose(a.file) == 0) {
                        a.file = nullptr;
                        if (std::rename(a.partPath.c_str(), a.finalPath.c_str()) == 0)
                            return finishTrack(true, false, {});
                    }
                    a.file = nullptr;
                    return finishTrack(false, false, std::string("cannot write the download: ") + std::strerror(errno));
                }
                const bool permanent = a.error == "Not available for download" || a.error.starts_with("the core does not support");
                finishTrack(false, permanent, !a.error.empty() ? a.error : !resp.error.empty() ? resp.error : "the download ended early");
            };
            m_active->httpId = http::Client::instance().stream(req, h);
        });
    });
}

void Downloads::finishTrack(bool ok, bool permanent, const std::string &error)
{
    if (!m_active)
        return;
    std::unique_ptr<Active> a = std::move(m_active);
    if (a->file) {
        std::fclose(a->file);
        a->file = nullptr;
    }
    if (!a->partPath.empty())
        ::unlink(a->partPath.c_str());
    Json &items = m_index["items"];
    if (!a->trackId.empty() && m_index["tracks"].contains(a->trackId)) {
        Json &t = m_index["tracks"][a->trackId];
        if (ok) {
            // A new quality replaces the old file only now (it played until here).
            const std::string old = jstr(t, "file");
            const std::string file = std::filesystem::path(a->finalPath).filename().string();
            if (!old.empty() && old != file)
                ::unlink((m_root + "/media/" + old).c_str());
            t["status"] = "completed";
            t["file"] = file;
            t["fileSize"] = a->received;
            t["quality"] = a->quality;
            t["meta"] = a->meta;
            t["playbackInfo"] = a->playbackInfo;
            t["contentType"] = jget(a->meta, "mime_type");
            t["completedAt"] = isoNow();
            t.erase("error");
        } else {
            t["status"] = jstr(t, "file").empty() ? "pending" : "completed";
            t["error"] = error;
        }
    }
    if (!ok && items.contains(a->key)) {
        Json &item = items[a->key];
        const int retries = jint(item, "retries") + 1;
        item["retries"] = retries;
        if (permanent || retries >= kMaxRetries) {
            item["status"] = "failed";
            item["error"] = error;
            logWarning("arcd: download of {} failed: {}", a->key, error);
        } else {
            logInfo("arcd: download of {} interrupted ({}), trying again", a->key, error);
            saveIndex();
            publish();
            m_retryTimer.start(2000 * retries);
            return;
        }
    }
    saveIndex();
    publish();
    schedulePump();
}

void Downloads::completeItem(const std::string &key)
{
    Json &item = m_index["items"][key];
    int64_t size = 0;
    for (const auto &tid : item["trackIds"])
        size += jint64(jget(m_index["tracks"], jstr(tid)), "fileSize");
    const bool wasCompleted = !jget(item, "completedAt").is_null() && jstr(item, "sentQuality") == jstr(item, "quality");
    item["status"] = "completed";
    item["completedAt"] = isoNow();
    item["sizeBytes"] = size;
    item["retries"] = 0;
    item.erase("error");
    if (!wasCompleted) {
        // Sent with the next /sync (cause "download"); kept in the queue until the Core took it.
        m_sync.addMutation({{"mutationType", "downloadCompleted"}, {"profileId", m_session.profileId()},
                            {"item", {{"objectType", jstr(item, "objectType")}, {"objectId", jstr(item, "objectId")}}},
                            {"downloadMode", jstr(item, "mode")}, {"downloadQuality", jstr(item, "quality")}, {"downloadSizeBytes", size}},
                           0);
        item["sentQuality"] = jstr(item, "quality");
    }
    saveIndex();
    publish();
    changed.emit();
}

void Downloads::cancelActive()
{
    if (!m_active)
        return;
    if (m_active->httpId)
        http::Client::instance().cancel(m_active->httpId);
    if (m_active->file)
        std::fclose(m_active->file), m_active->file = nullptr;
    if (!m_active->partPath.empty())
        ::unlink(m_active->partPath.c_str());
    if (!m_active->trackId.empty() && m_index["tracks"].contains(m_active->trackId)) {
        Json &t = m_index["tracks"][m_active->trackId];
        t["status"] = jstr(t, "file").empty() ? "pending" : "completed";
    }
    m_active.reset();
    saveIndex();
}

void Downloads::removeFile(const std::string &trackId)
{
    Json &tracks = m_index["tracks"];
    if (!tracks.contains(trackId))
        return;
    if (const std::string f = jstr(tracks[trackId], "file"); !f.empty())
        ::unlink((m_root + "/media/" + f).c_str());
    tracks.erase(trackId);
}

void Downloads::remove(const std::string &key, const std::string &reason, bool sendMutation)
{
    Json &items = m_index["items"];
    if (!items.contains(key))
        return;
    if (m_active && m_active->key == key)
        cancelActive();
    const Json item = items[key];
    items.erase(key);
    // Shared tracks stay while another downloaded item holds them.
    for (const auto &tid : jget(item, "trackIds")) {
        Json &t = m_index["tracks"][jstr(tid)];
        if (!t.is_object())
            continue;
        auto &refs = t["refs"];
        refs.erase(std::remove(refs.begin(), refs.end(), Json(key)), refs.end());
        if (refs.empty())
            removeFile(jstr(tid));
    }
    if (m_index["tracks"].is_object())
        for (auto it = m_index["tracks"].begin(); it != m_index["tracks"].end();)
            it = it.value().is_null() ? m_index["tracks"].erase(it) : std::next(it);
    ::unlink((m_root + "/pages/" + safeName(jstr(item, "objectType") + "-" + jstr(item, "objectId")) + ".json").c_str());
    const bool completed = !jget(item, "completedAt").is_null();
    if (sendMutation && (completed || jstr(item, "mode") == "smart"))
        m_sync.addMutation({{"mutationType", "downloadRemoved"}, {"profileId", m_session.profileId()},
                            {"item", {{"objectType", jstr(item, "objectType")}, {"objectId", jstr(item, "objectId")}}},
                            {"downloadMode", jstr(item, "mode")},
                            {"removalReason", completed ? reason : (jstr(item, "mode") == "smart" ? "cancel_pending_smart_download" : reason)}});
    saveIndex();
    publish();
    changed.emit();
    schedulePump();
}

// ---- props --------------------------------------------------------------------------------------------------------

void Downloads::publish()
{
    Json rows = Json::array();
    std::vector<std::pair<std::string, const Json *>> sorted;
    for (const auto &[k, item] : jget(m_index, "items").items())
        sorted.push_back({k, &item});
    // Completed first, newest download first ("Date downloaded"), then the queue in order.
    std::stable_sort(sorted.begin(), sorted.end(), [](const auto &a, const auto &b) {
        const bool ca = jstr(*a.second, "status") == "completed", cb = jstr(*b.second, "status") == "completed";
        if (ca != cb)
            return ca;
        return ca ? jstr(*a.second, "completedAt") > jstr(*b.second, "completedAt") : jstr(*a.second, "requestedAt") < jstr(*b.second, "requestedAt");
    });
    int completed = 0, queued = 0, failed = 0;
    for (const auto &[k, ip] : sorted) {
        const Json &item = *ip;
        int done = 0;
        double progress = 0;
        const Json &ids = jget(item, "trackIds");
        for (const auto &tid : ids) {
            const Json &t = jget(jget(m_index, "tracks"), jstr(tid));
            if (jstr(t, "status") == "completed" && jstr(t, "quality") == jstr(item, "quality"))
                ++done;
        }
        if (!ids.empty())
            progress = double(done) / double(ids.size());
        if (m_active && m_active->key == k && m_active->expected > 0 && !ids.empty())
            progress += std::min(1.0, double(m_active->received) / double(m_active->expected)) / double(ids.size());
        std::string status = jstr(item, "status");
        if (status == "queued" && m_active && m_active->key == k)
            status = "inProgress";
        else if (status == "queued" && !jget(item, "completedAt").is_null())
            status = "waitingToConvert";
        else if (status == "queued" && m_paused)
            status = "paused";
        completed += status == "completed";
        failed += status == "failed";
        queued += status != "completed" && status != "failed";
        const Json &o = jget(item, "object");
        std::string title = jstr(o, "title");
        if (title.empty())
            title = jstr(o, "name");
        std::string image = jstr(o, "imageUri");
        if (image.empty() && jget(o, "imageUris").is_array() && !jget(o, "imageUris").empty())
            image = jstr(jget(o, "imageUris")[0]);
        // ARC's row subtitle format ("OPUS 48 kHz, 256kbps", "FLAC 44.1 kHz 16bit"): the first downloaded track's.
        std::string format;
        for (const auto &tid : ids) {
            const Json &f = jget(jget(jget(jget(m_index, "tracks"), jstr(tid)), "meta"), "track_format");
            if (!f.is_object())
                continue;
            std::string name = jstr(f, "format");
            for (auto &ch : name)
                ch = char(std::toupper(static_cast<unsigned char>(ch)));
            const double rate = jdouble(f, "sample_rate") / 1000.0;
            char r[32];
            std::snprintf(r, sizeof r, rate == int(rate) ? "%.0f kHz" : "%.1f kHz", rate);
            format = name + " " + r;
            if (const int64_t br = jint64(f, "bit_rate"); br > 0)
                format += ", " + std::to_string(br / 1000) + "kbps";
            else if (const int bits = jint(f, "bits_per_sample"); bits > 0)
                format += " " + std::to_string(bits) + "bit";
            break;
        }
        rows.push_back({{"id", k}, {"objectType", jget(item, "objectType")}, {"objectId", jget(item, "objectId")}, {"format", format},
                        {"mode", jget(item, "mode")}, {"status", status}, {"quality", jget(item, "quality")},
                        {"requestedAt", jget(item, "requestedAt")}, {"completedAt", jget(item, "completedAt")},
                        {"sizeBytes", jget(item, "sizeBytes")}, {"tracksTotal", int(ids.size())}, {"tracksDone", done},
                        {"progress", progress}, {"title", title}, {"subtitle", jstrOr(o, "albumArtist", jstr(o, "curatedBy"))},
                        {"imageUri", image}, {"image", loomapi::imageKey(image)}, {"error", jget(item, "error")}});
    }
    m_models.rows("downloads", {})->setRows(rows);
    m_models.rows("downloads", {})->setLoading(false);
    const Json &ds = jget(m_store.data(), "downloadSettings");
    const Json &sd = jget(m_store.data(), "smartDownloads");
    const Json st = storage();
    const int64_t buffer = jint64(st, "bufferBytes"), freeb = jint64(st, "freeBytes");
    const int64_t capacity = freeb - buffer;   // availableCapacity (17.4)
    const int64_t used = smartBytes();
    const int64_t maxSize = jint64Or(sd, "maxTotalContentSize", 5 * kGiB);
    Json active;
    if (m_active && !m_active->trackId.empty())
        active = {{"objectType", jstr(jget(jget(m_index, "items"), m_active->key), "objectType")},
                  {"objectId", jstr(jget(jget(m_index, "items"), m_active->key), "objectId")}, {"trackId", m_active->trackId},
                  {"received", m_active->received}, {"expected", m_active->expected}};
    std::string smartState = !jbool(sd, "enabled") ? "idle" : m_smartRunning ? "active" : smartBlocked().empty() ? "idle" : "paused";
    m_props.set("downloads", {
        {"state", m_state}, {"paused", m_paused}, {"wifiOnly", jboolOr(ds, "wifiOnly", true)},
        {"quality", jstrOr(ds, "quality", "lossyHigh")}, {"storage", st}, {"active", active},
        {"counts", {{"completed", completed}, {"queued", queued}, {"failed", failed}}},
        {"smart", {{"enabled", jbool(sd, "enabled")}, {"maxTotalContentSize", maxSize}, {"minBytes", kSmartMin},
                   {"maxBytes", std::max<int64_t>(kSmartMin, capacity + used)}, {"usedBytes", used},
                   {"availableBytes", std::max<int64_t>(0, capacity)},
                   {"enoughSpace", capacity >= kSmartMin}, {"requiredFreeBytes", buffer + kSmartMin},
                   {"state", smartState}, {"blocked", smartBlocked().empty() ? Json() : Json(smartBlocked())},
                   {"lastResult", m_smartResult.empty() ? Json() : Json(m_smartResult)},
                   {"lastUpdate", jget(jget(m_index, "smart"), "lastUpdate")},
                   {"bytesPerSecond", m_estimate.is_object() ? m_estimate : Json()}}}});
}

// ---- Smart Downloads ----------------------------------------------------------------------------------------------

std::string Downloads::smartBlocked() const
{
    const Json &sd = jget(m_store.data(), "smartDownloads");
    if (!jbool(sd, "enabled"))
        return "notEnabled";
    if (m_session.profileId().empty())
        return "profileNotSelected";
    if (m_root.empty() || m_session.offline() || !m_env.online())
        return "prohibitedByEnvironmentRules";
    if (m_env.cellular() || m_paused || manualPending() || !m_env.batteryOk(0.2))
        return "prohibitedByEnvironmentRules";
    return {};
}

void Downloads::armSmartTimer()
{
    m_smartTimer.stop();
    if (!jbool(jget(m_store.data(), "smartDownloads"), "enabled"))
        return;
    // At most every 15 min after an answer; a failed request is checked again after 5 min (ARC's re-check timer).
    const int64_t now = currentMSecsSinceEpoch();
    const int64_t last = jint64(jget(m_index, "smart"), "lastUpdateMs");
    const int64_t due = std::max(last + kSmartIntervalMs, m_smartAttemptMs + 5 * 60 * 1000) - now;
    m_smartTimer.start(int(std::clamp<int64_t>(due, 1000, kSmartIntervalMs)));
}

void Downloads::smartRequest(bool force, bool retried)
{
    if (m_smartRunning)
        return;
    if (const std::string why = smartBlocked(); !why.empty()) {
        m_smartResult = why;
        return publish();
    }
    const int64_t last = jint64(jget(m_index, "smart"), "lastUpdateMs");
    if (!force && last && currentMSecsSinceEpoch() - last < kSmartIntervalMs) {
        m_smartResult = "intervalNotExpired";
        armSmartTimer();
        return publish();
    }
    if (m_sync.token().empty()) {
        m_sync.syncNow([this, force, g = m_life.guard()](bool ok, const std::string &) {
            if (g && ok && !m_sync.token().empty())
                smartRequest(force, true);
        });
        return;
    }
    const Json &sd = jget(m_store.data(), "smartDownloads");
    const Json st = storage();
    const int64_t capacity = jint64(st, "freeBytes") - jint64(st, "bufferBytes");
    const int64_t avail = std::min(jint64Or(sd, "maxTotalContentSize", 5 * kGiB), capacity) - smartBytes();
    const std::string quality = jstrOr(jget(m_store.data(), "downloadSettings"), "quality", "lossyHigh");
    m_smartRunning = true;
    m_smartAttemptMs = currentMSecsSinceEpoch();
    publish();
    m_session.coreCall("/download/smart", {{"profileId", m_session.profileId()}, {"token", m_sync.token()},
                                           {"downloadQuality", quality}, {"availableStorageBytes", avail}},
                       [this, force, retried, avail, g = m_life.guard()](CoreReply &r) {
        if (!g)
            return;
        m_smartRunning = false;
        if (!r.ok()) {
            m_smartResult = "generalFailure";
            logWarning("arcd: smart downloads: {}", r.error.empty() ? "HTTP " + std::to_string(r.status) : r.error);
            armSmartTimer();
            return publish();
        }
        if (jstr(r.value, "status") == "unknownToken") {
            // The Core has no state for this token: /sync, then once more.
            if (retried) {
                m_smartResult = "generalFailure";
                return publish();
            }
            m_sync.syncNow([this, force, g](bool ok, const std::string &) {
                if (g && ok)
                    smartRequest(force, true);
            });
            return;
        }
        m_index["smart"]["lastUpdateMs"] = currentMSecsSinceEpoch();
        m_index["smart"]["lastUpdate"] = isoNow();
        int changes = 0;
        for (const auto &x : jget(r.value, "remove")) {
            const std::string key = itemKey(jstr(x, "objectType"), jstr(x, "objectId"));
            const Json &item = jget(m_index["items"], key);
            if (item.is_object() && jstr(item, "mode") == "smart") {
                remove(key, avail < 0 ? "storage_budget_reduction" : "content_rotation");
                ++changes;
            }
        }
        for (const auto &x : jget(r.value, "download")) {
            const std::string type = jstr(x, "objectType"), id = jstr(x, "objectId");
            if ((type != "album" && type != "playlist") || !safeRouteId(id) || m_index["items"].contains(itemKey(type, id)))
                continue;
            request(type, id, "smart", false, [](bool, const Json &) {});
            ++changes;
        }
        m_smartResult = changes ? "updatesReceived" : "noUpdatesExist";
        saveIndex();
        armSmartTimer();
        publish();
    });
}

void Downloads::smartEstimate(ipc::Reply reply)
{
    m_session.coreCall("/download/library/estimatedsize", Json::object(), [this, reply, g = m_life.guard()](CoreReply &r) {
        if (!g)
            return;
        if (!r.ok())
            return reply(false, r.error.empty() ? "HTTP " + std::to_string(r.status) : r.error);
        m_estimate = r.value;
        publish();
        reply(true, r.value);
    });
}

void Downloads::smartTurnOff()
{
    // "Anything you've manually downloaded or kept will be preserved."
    std::vector<std::string> keys;
    for (const auto &[k, item] : m_index["items"].items())
        if (jstr(item, "mode") == "smart")
            keys.push_back(k);
    for (const auto &k : keys)
        remove(k, "storage_budget_reduction");
}

// ---- IPC ----------------------------------------------------------------------------------------------------------

void Downloads::registerCalls(ipc::Server &server)
{
    auto ok = [](ipc::Reply &r, Json v = Json::object()) { r(true, v); };
    server.addCall("download", [this](const Json &a, ipc::Reply r) {
        request(jstr(a, "objectType"), jstr(a, "objectId"), "manual", jbool(a, "force"), r);
    });
    server.addCall("removeDownload", [this, ok](const Json &a, ipc::Reply r) {
        const std::string key = itemKey(jstr(a, "objectType"), jstr(a, "objectId"));
        if (!m_index["items"].contains(key))
            return r(false, "not downloaded");
        remove(key, "manual");
        ok(r);
    });
    server.addCall("removeAllDownloads", [this, ok](const Json &, ipc::Reply r) {
        // "Delete all downloads": the queue too, every file, the cached pages; downloadRemoved per item.
        std::vector<std::string> keys;
        for (const auto &[k, item] : m_index["items"].items())
            keys.push_back(k);
        for (const auto &k : keys)
            remove(k, "manual");
        ok(r);
    });
    server.addCall("removeQueuedDownloads", [this, ok](const Json &, ipc::Reply r) {
        std::vector<std::string> keys;
        for (const auto &[k, item] : m_index["items"].items())
            if (jstr(item, "status") != "completed")
                keys.push_back(k);
        for (const auto &k : keys)
            remove(k, "manual");
        ok(r);
    });
    server.addCall("retryFailedDownloads", [this, ok](const Json &, ipc::Reply r) {
        for (auto &[k, item] : m_index["items"].items())
            if (jstr(item, "status") == "failed") {
                item["status"] = "queued";
                item["retries"] = 0;
                item.erase("error");
            }
        saveIndex();
        schedulePump();
        ok(r);
    });
    server.addCall("removeFailedDownloads", [this, ok](const Json &, ipc::Reply r) {
        std::vector<std::string> keys;
        for (const auto &[k, item] : m_index["items"].items())
            if (jstr(item, "status") == "failed")
                keys.push_back(k);
        for (const auto &k : keys)
            remove(k, "manual");
        ok(r);
    });
    server.addCall("setDownloadsPaused", [this, ok](const Json &a, ipc::Reply r) {
        m_paused = jbool(a, "on");
        if (m_paused)
            cancelActive();
        schedulePump();
        publish();
        ok(r);
    });
    server.addCall("setDownloadSettings", [this, ok](const Json &a, ipc::Reply r) {
        Json &ds = m_store.data()["downloadSettings"];
        if (!ds.is_object())
            ds = Json::object();
        if (a.contains("wifiOnly")) {
            if (!jget(a, "wifiOnly").is_boolean())
                return r(false, "wifiOnly is a boolean");
            ds["wifiOnly"] = jbool(a, "wifiOnly");
        }
        if (a.contains("quality")) {
            const std::string q = jstr(a, "quality");
            if (!validQuality(q))
                return r(false, "quality is original, cd, lossyHigh or lossy");
            if (q != jstrOr(ds, "quality", "lossyHigh")) {
                ds["quality"] = q;
                // change_quality: every download is fetched again at the new quality (waitingToConvert).
                if (m_active)
                    cancelActive();
                for (auto &[k, item] : m_index["items"].items()) {
                    item["quality"] = q;
                    if (jstr(item, "status") == "completed")
                        item["status"] = "queued";
                    item["prepared"] = false;
                }
                saveIndex();
            }
        }
        m_store.save();
        publish();
        schedulePump();
        ok(r);
    });
    server.addCall("downloadStatus", [this](const Json &a, ipc::Reply r) {
        // {trackIds: [...]} -> {<trackId>: status}; {objectType, objectId} -> the item's row status.
        Json out = Json::object();
        for (const auto &t : jget(a, "trackIds")) {
            const Json &tr = jget(jget(m_index, "tracks"), jstr(t));
            if (tr.is_object())
                out[jstr(t)] = !localTrack(jstr(t)).is_null() ? "completed" : jstrOr(tr, "status", "pending");
        }
        r(true, out);
    });
    server.addCall("playDownload", [this](const Json &a, ipc::Reply r) {
        // The tracks of a downloaded album or playlist, from what was stored with it (works offline).
        r(true, Json {{"tracks", itemTracks(jstr(a, "objectType"), jstr(a, "objectId"))}});
    });
    server.addCall("setSmartDownloads", [this, ok](const Json &a, ipc::Reply r) {
        Json &sd = m_store.data()["smartDownloads"];
        if (!sd.is_object())
            sd = Json::object();
        bool force = false;
        if (a.contains("maxTotalContentSize")) {
            const Json &v = jget(a, "maxTotalContentSize");
            if (!v.is_number() || v.get<double>() < double(kSmartMin))
                return r(false, "maxTotalContentSize is at least 5 GB");
            const int64_t before = jint64Or(sd, "maxTotalContentSize", 5 * kGiB);
            sd["maxTotalContentSize"] = int64_t(v.get<double>());
            force = force || before != jint64(sd, "maxTotalContentSize");
        }
        if (a.contains("enabled")) {
            if (!jget(a, "enabled").is_boolean())
                return r(false, "enabled is a boolean");
            const bool on = jbool(a, "enabled");
            if (on && !jbool(sd, "enabled")) {
                const Json st = storage();
                if (jint64(st, "freeBytes") - jint64(st, "bufferBytes") < kSmartMin)
                    return r(false, "You must have at least " + std::to_string((jint64(st, "bufferBytes") + kSmartMin) / 1000000000) + " GB of free space to use Smart Downloads.");
                force = true;
            }
            sd["enabled"] = on;
            if (!on) {
                m_smartTimer.stop();
                smartTurnOff();
            }
        }
        m_store.save();
        publish();
        if (force && jbool(sd, "enabled"))
            smartRequest(true);
        ok(r);
    });
    server.addCall("smartDownloadsEstimate", [this](const Json &, ipc::Reply r) { smartEstimate(r); });
    server.addCall("smartDownloadsUpdate", [this, ok](const Json &, ipc::Reply r) {
        smartRequest(true);
        ok(r);
    });
}

} // namespace arc
